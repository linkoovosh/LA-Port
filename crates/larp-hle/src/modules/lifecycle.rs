//! The title's life cycle. A console title is never told it is closing:
//! quitting it or launching a new game first suspends it (its suspend
//! routines run, and it has a second to save) and then ends the process.
//! Closing the title's window does the same here; a new launch then starts
//! `larp` again, which waits for this process to be gone.
#![allow(non_snake_case)]
#![allow(clippy::not_unsafe_ptr_arg_deref)]
#![allow(clippy::too_many_arguments)]

use std::ffi::c_void;
use std::sync::atomic::{AtomicBool, AtomicUsize, Ordering};
use std::sync::{Mutex, MutexGuard};
use std::time::Duration;

use windows_sys::Win32::Foundation::{HINSTANCE, HWND, LPARAM, LRESULT, RECT, WPARAM};
use windows_sys::Win32::System::Threading::{GetCurrentProcess, TerminateProcess};
use windows_sys::Win32::UI::WindowsAndMessaging::{self as wm, HMENU};
use windows_sys::core::{PCSTR, PCWSTR, w};

use crate::{HleModule, hle_export};

type Routine = extern "system" fn(quiesced: u8, context: *mut c_void);

/// Registration id, routine and context of each suspend routine.
static ROUTINES: Mutex<Vec<(usize, Routine, usize)>> = Mutex::new(Vec::new());

fn routines() -> MutexGuard<'static, Vec<(usize, Routine, usize)>> {
    ROUTINES.lock().unwrap_or_else(|e| e.into_inner())
}

/// How long the console lets suspend routines run before it ends the title.
const SUSPEND_DEADLINE: Duration = Duration::from_secs(1);

const ERROR_INVALID_PARAMETER: u32 = 87;

pub extern "system" fn RegisterAppStateChangeNotification(
    routine: Option<Routine>,
    context: *mut c_void,
    registration: *mut usize,
) -> u32 {
    let Some(routine) = routine else {
        return ERROR_INVALID_PARAMETER;
    };
    if registration.is_null() {
        return ERROR_INVALID_PARAMETER;
    }
    static NEXT: AtomicUsize = AtomicUsize::new(1);
    let id = NEXT.fetch_add(1, Ordering::Relaxed);
    routines().push((id, routine, context as usize));
    // SAFETY: checked non-null; the title passes room for its registration.
    unsafe { registration.write(id) };
    0
}

pub extern "system" fn UnregisterAppStateChangeNotification(registration: usize) {
    routines().retain(|&(id, ..)| id != registration);
}

/// The window procedure a title window had before ours.
const TITLE_PROC: PCWSTR = w!("larp.wndproc");

pub extern "system" fn CreateWindowExW(
    ex_style: u32,
    class: PCWSTR,
    name: PCWSTR,
    style: u32,
    x: i32,
    y: i32,
    width: i32,
    height: i32,
    parent: HWND,
    menu: HMENU,
    instance: HINSTANCE,
    param: *const c_void,
) -> HWND {
    let (x, y, width, height) = fit(parent, x, y, width, height);
    // SAFETY: the title's own arguments, forwarded (the size fitted).
    let hwnd = unsafe {
        wm::CreateWindowExW(
            ex_style, class, name, style, x, y, width, height, parent, menu, instance, param,
        )
    };
    hook(hwnd);
    hwnd
}

/// See [`CreateWindowExW`].
pub extern "system" fn CreateWindowExA(
    ex_style: u32,
    class: PCSTR,
    name: PCSTR,
    style: u32,
    x: i32,
    y: i32,
    width: i32,
    height: i32,
    parent: HWND,
    menu: HMENU,
    instance: HINSTANCE,
    param: *const c_void,
) -> HWND {
    let (x, y, width, height) = fit(parent, x, y, width, height);
    // SAFETY: the title's own arguments, forwarded (the size fitted).
    let hwnd = unsafe {
        wm::CreateWindowExA(
            ex_style, class, name, style, x, y, width, height, parent, menu, instance, param,
        )
    };
    hook(hwnd);
    hwnd
}

/// A console title sizes its window to its render target (
/// the title: 3840x2160 on a Series X), which can exceed the host's screen.
/// A top-level window larger than the work area is shrunk to fit, keeping
/// its proportions, and centred; what it shows is scaled to it (the swap
/// chain stretches).
fn fit(parent: HWND, x: i32, y: i32, width: i32, height: i32) -> (i32, i32, i32, i32) {
    // LinkoArts 0.49.9: the monitor asked for, from the start (the window is not moved there
    // later, while the title builds its shaders and does not answer).
    if parent.is_null()
        && let Some(placed) = asked_placement(width, height)
    {
        tracing::info!(?placed, width, height, "title window: made where LARP_WINDOW_DISPLAY / LARP_WINDOW_POS put it");
        return placed;
    }
    let mut area = RECT::default();
    // SAFETY: `area` receives the primary monitor's work area.
    let known =
        unsafe { wm::SystemParametersInfoW(wm::SPI_GETWORKAREA, 0, (&raw mut area).cast(), 0) };
    let fitted = fit_into(&area, width, height);
    if !parent.is_null() || known == 0 || fitted == (width, height) {
        return (x, y, width, height);
    }
    tracing::debug!(width, height, to = ?fitted, "title window: fitted to the screen");
    let (w, h) = fitted;
    let left = area.left + (area.right - area.left - w) / 2;
    let top = area.top + (area.bottom - area.top - h) / 2;
    (left, top, w, h)
}

/// Where the title's window goes when the environment says (LinkoArts 0.49.9: every test run is
/// on the owner's second monitor): `LARP_WINDOW_DISPLAY=N`, centred in the work area of display N
/// (`\\.\DISPLAYN`), or `LARP_WINDOW_POS=x,y`, its top left there; the size fitted to that
/// monitor's work area as [`fit`] fits it to the primary one. Coordinates are those this thread's
/// DPI awareness gives both the monitors' and the window's. `None`: not asked, or no such monitor.
fn asked_placement(want_w: i32, want_h: i32) -> Option<(i32, i32, i32, i32)> {
    use windows_sys::Win32::Foundation::POINT;
    use windows_sys::Win32::Graphics::Gdi::{MONITOR_DEFAULTTONEAREST, MonitorFromPoint};
    if let Some((x, y)) = std::env::var("LARP_WINDOW_POS").ok().as_deref().and_then(position) {
        // SAFETY: a plain query of the monitor nearest a point.
        let monitor = unsafe { MonitorFromPoint(POINT { x, y }, MONITOR_DEFAULTTONEAREST) };
        let (w, h) = work_area(monitor).map_or((want_w, want_h), |area| fit_into(&area, want_w, want_h));
        return Some((x, y, w, h));
    }
    let number = std::env::var("LARP_WINDOW_DISPLAY").ok().as_deref().and_then(display_number)?;
    let Some(area) = display_area(number) else {
        tracing::warn!(number, "title window: LARP_WINDOW_DISPLAY names no such display; placed as usual");
        return None;
    };
    Some(centred(&area, want_w, want_h))
}

/// `x,y` in `LARP_WINDOW_POS`.
fn position(text: &str) -> Option<(i32, i32)> {
    let (x, y) = text.split_once(',')?;
    Some((x.trim().parse().ok()?, y.trim().parse().ok()?))
}

/// `N` in `LARP_WINDOW_DISPLAY` (1 and up).
fn display_number(text: &str) -> Option<u32> {
    text.trim().parse().ok().filter(|&n| n >= 1)
}

/// The number of a display device name, `\\.\DISPLAY2` -> 2.
fn number_of_device(name: &[u16]) -> Option<u32> {
    let end = name.iter().position(|&c| c == 0).unwrap_or(name.len());
    let name = String::from_utf16_lossy(&name[..end]);
    name.strip_prefix(r"\\.\DISPLAY")?.parse().ok()
}

/// `width` x `height` fitted into `area` ([`fit_into`]) and centred in it.
fn centred(area: &RECT, width: i32, height: i32) -> (i32, i32, i32, i32) {
    let (w, h) = fit_into(area, width, height);
    let (w, h) = if w <= 0 || h <= 0 { (area.right - area.left, area.bottom - area.top) } else { (w, h) };
    (area.left + (area.right - area.left - w) / 2, area.top + (area.bottom - area.top - h) / 2, w, h)
}

/// The work area of a monitor.
fn work_area(monitor: windows_sys::Win32::Graphics::Gdi::HMONITOR) -> Option<RECT> {
    use windows_sys::Win32::Graphics::Gdi::{GetMonitorInfoW, MONITORINFO};
    // SAFETY: plain data the call fills; its size set.
    let mut info: MONITORINFO = unsafe { std::mem::zeroed() };
    info.cbSize = size_of::<MONITORINFO>() as u32;
    // SAFETY: a query of a monitor handle Windows gave.
    (unsafe { GetMonitorInfoW(monitor, &mut info) } != 0).then_some(info.rcWork)
}

/// The work area of display `number` (`\\.\DISPLAY<number>`), if there is one.
fn display_area(number: u32) -> Option<RECT> {
    use windows_sys::Win32::Foundation::LPARAM;
    use windows_sys::Win32::Graphics::Gdi::{EnumDisplayMonitors, GetMonitorInfoW, HDC, HMONITOR, MONITORINFO, MONITORINFOEXW};
    struct Search {
        number: u32,
        found: Option<RECT>,
    }
    unsafe extern "system" fn each(monitor: HMONITOR, _: HDC, _: *mut RECT, data: LPARAM) -> i32 {
        // SAFETY: the search below, alive through the enumeration.
        let search = unsafe { &mut *(data as *mut Search) };
        // SAFETY: plain data the call fills; its size set.
        let mut info: MONITORINFOEXW = unsafe { std::mem::zeroed() };
        info.monitorInfo.cbSize = size_of::<MONITORINFOEXW>() as u32;
        // SAFETY: a monitor Windows enumerates; MONITORINFOEXW starts with a MONITORINFO.
        let known = unsafe { GetMonitorInfoW(monitor, (&raw mut info).cast::<MONITORINFO>()) } != 0;
        if known && number_of_device(&info.szDevice) == Some(search.number) {
            search.found = Some(info.monitorInfo.rcWork);
            return 0;
        }
        1
    }
    let mut search = Search { number, found: None };
    // SAFETY: every monitor of the desktop; the callback reads `search` only while this runs.
    unsafe { EnumDisplayMonitors(std::ptr::null_mut(), std::ptr::null(), Some(each), (&raw mut search) as LPARAM) };
    search.found
}

/// `width` x `height` scaled down to fit `area`, or unchanged if it fits
/// (or is `CW_USEDEFAULT`).
fn fit_into(area: &RECT, width: i32, height: i32) -> (i32, i32) {
    let (aw, ah) = (area.right - area.left, area.bottom - area.top);
    if width <= 0 || height <= 0 || aw <= 0 || ah <= 0 || (width <= aw && height <= ah) {
        return (width, height);
    }
    let scale = f64::min(
        f64::from(aw) / f64::from(width),
        f64::from(ah) / f64::from(height),
    );
    (
        (f64::from(width) * scale) as i32,
        (f64::from(height) * scale) as i32,
    )
}

/// Puts our procedure in front of the title's.
fn hook(hwnd: HWND) {
    // The layer's own window, when the picture is shown there, gives its messages to the same
    // handler as the title's window does below.
    larp_gpu::on_presenter_message(Some(super::gameinput::mouse::handle_window_message));
    if hwnd.is_null() {
        return;
    }
    set_icon(hwnd);
    // SAFETY: a window this thread just created. The title's procedure is
    // stored before ours can run.
    unsafe {
        let title = wm::GetWindowLongPtrW(hwnd, wm::GWLP_WNDPROC);
        wm::SetPropW(hwnd, TITLE_PROC, title as *mut c_void);
        wm::SetWindowLongPtrW(hwnd, wm::GWLP_WNDPROC, window_proc as *const () as isize);
    }
}

/// LinkoArts 0.49.10: the program's own icon (resource 1 of the executable, the LA ARTS logo)
/// on the title's window, big and small, for its title bar, the taskbar and Alt+Tab. Nothing if
/// the executable has none.
fn set_icon(hwnd: HWND) {
    use windows_sys::Win32::System::LibraryLoader::GetModuleHandleW;
    // SAFETY: plain queries and loads from this process's own executable; the window is one
    // this thread just made. The icons stay for the window's life (the process's).
    unsafe {
        let exe = GetModuleHandleW(std::ptr::null());
        // Each at its own size, so that Windows takes the ICO's frame of that size (the 16 and 24
        // pixel frames are cut to the sign) rather than shrinking the 32; not shared, as a shared
        // load is cached by resource and could give the other size back.
        for (which, x, y) in [(wm::ICON_BIG, wm::SM_CXICON, wm::SM_CYICON), (wm::ICON_SMALL, wm::SM_CXSMICON, wm::SM_CYSMICON)] {
            let (cx, cy) = (wm::GetSystemMetrics(x), wm::GetSystemMetrics(y));
            let icon = wm::LoadImageW(exe, 1usize as PCWSTR, wm::IMAGE_ICON, cx, cy, wm::LR_DEFAULTCOLOR);
            if !icon.is_null() {
                wm::SendMessageW(hwnd, wm::WM_SETICON, which as WPARAM, icon as LPARAM);
            }
        }
    }
}

/// A later subclass gets first refusal on cursor and mouse messages.
/// Never splice it out or install our procedure again above it.
#[allow(dead_code)] // VODKA 0.8's own F10 asks it; LinkoArts' menu does not.
pub(crate) fn title_subclassed(hwnd: HWND) -> bool {
    // SAFETY: read-only queries on our foreground window.
    unsafe {
        !wm::GetPropW(hwnd, TITLE_PROC).is_null()
            && wm::GetWindowLongPtrW(hwnd, wm::GWLP_WNDPROC) != window_proc as *const () as isize
    }
}

extern "system" fn window_proc(
    hwnd: HWND,
    message: u32,
    wparam: WPARAM,
    lparam: LPARAM,
) -> LRESULT {
    // A close: the user's (close button, Alt+F4, window or taskbar menu),
    // or a WM_CLOSE sent to the window from outside (Task Manager's End
    // task, taskkill without /F, a tool). A console title never sees
    // either; passed on, a WM_CLOSE reaches the title's procedure, which
    // destroys the window under the swap chain and frame generation.
    if larp_gpu::closes_game_window(hwnd, message, wparam) {
        end_title("window closed", Box::new(|| {}));
        return 0;
    }
    // Alt or F10 puts a window into menu mode: the system runs a modal menu
    // loop on the thread that owns the window, which is the title's. The
    // title then stops (no frames, no input) until a key ends the loop, and
    // nothing shows it, since the window has no menu bar;
    // the title aborts itself about half a minute later. A console has no window
    // menu. The mouse still opens it from the title bar.
    if message == wm::WM_SYSCOMMAND && wparam & 0xFFF0 == wm::SC_KEYMENU as usize {
        return 0;
    }
    // Alt+Enter is the layer's (a console title has no such key): the
    // window the picture is shown in becomes a borderless one over its
    // monitor, or goes back.
    if larp_gpu::alt_enter(hwnd, message, wparam, lparam) {
        return 0;
    }
    // Mouse and keyboard (`gameinput::mouse`): buttons, the wheel, raw motion, the cursor.
    if super::gameinput::mouse::handle_window_message(hwnd, message, wparam, lparam) {
        // DefWindowProc asks the parent first and honors its cursor only on TRUE.
        return isize::from(message == wm::WM_SETCURSOR);
    }
    // LinkoArts 0.49.9: with LARP_KEEP_ACTIVE=1 the title is not told it lost the foreground (our
    // mouse handler above has seen it and let the cursor go), so a game on a second monitor does
    // not pause itself while the PC's user works on the first.
    if keep_active() && swallowed_when_kept(message, wparam) {
        static SAID: AtomicBool = AtomicBool::new(false);
        if !SAID.swap(true, Ordering::Relaxed) {
            tracing::info!("title window: deactivation kept from the title (LARP_KEEP_ACTIVE=1); it does not pause on focus loss");
        }
        return 0;
    }
    // SAFETY: the procedure `hook` stored, called the way the system would.
    unsafe {
        let title = wm::GetPropW(hwnd, TITLE_PROC);
        if message == wm::WM_NCDESTROY {
            wm::RemovePropW(hwnd, TITLE_PROC);
        }
        let title = std::mem::transmute::<*mut c_void, wm::WNDPROC>(title);
        wm::CallWindowProcW(title, hwnd, message, wparam, lparam)
    }
}

/// The window the picture is shown in is gone (`larp_gpu::on_window_gone`:
/// destroyed under the swap chain): the title ends as on a close, with no
/// `std::process::exit`, whose DLL teardown would run under the frame
/// generation threads.
/// `LARP_KEEP_ACTIVE` is 1, on, true or yes.
fn keep_active() -> bool {
    static ON: std::sync::OnceLock<bool> = std::sync::OnceLock::new();
    *ON.get_or_init(|| {
        std::env::var("LARP_KEEP_ACTIVE")
            .is_ok_and(|v| matches!(v.trim().to_ascii_lowercase().as_str(), "1" | "on" | "true" | "yes"))
    })
}

/// The messages that tell a window it lost the foreground or the keyboard: kept from the title
/// with [`keep_active`]. Activation itself, and everything else, still reaches it.
fn swallowed_when_kept(message: u32, wparam: WPARAM) -> bool {
    match message {
        wm::WM_ACTIVATEAPP => wparam == 0,
        wm::WM_ACTIVATE => (wparam & 0xFFFF) as u32 == wm::WA_INACTIVE,
        wm::WM_KILLFOCUS => true,
        _ => false,
    }
}

pub(crate) fn window_gone() {
    end_title("window gone", Box::new(|| {}));
}

/// Stop accepting async saves and drain pending commits while the save
/// workers are still running. Call only when the title is ending.
pub fn drain_saves() {
    super::xgamesave::shutdown();
}

/// Suspends the title as the console does when it ends it, runs `then`
/// (once), then ends the process. Returns at once; later calls do nothing.
pub(crate) fn end_title(why: &'static str, then: Box<dyn FnOnce() + Send>) {
    static ENDING: AtomicBool = AtomicBool::new(false);
    if ENDING.swap(true, Ordering::SeqCst) {
        return;
    }
    let suspend = routines().clone();
    tracing::info!(routines = suspend.len(), "title: suspending ({why})");
    // Whoever comes first (the routines or the deadline) runs `then`; the
    // other waits for it, so the process never ends halfway through.
    let then = std::sync::Arc::new(Mutex::new(Some(then)));
    let finish = move |how: &str| {
        let mut then = then.lock().unwrap_or_else(|e| e.into_inner());
        tracing::info!("title: ending ({how})");
        if let Some(then) = then.take() {
            // Suspend routines can submit saves. Drain before relaunch or
            // termination even when the suspend deadline won the race.
            drain_saves();
            then();
        }
        end();
    };
    let late = finish.clone();
    // Not on the calling thread: titles hand the suspend to their window
    // thread and wait for it inside the routine.
    std::thread::spawn(move || {
        larp_tracy::thread_name("larp: title suspend routines");
        super::placement::title_thread();
        for (_, routine, context) in suspend {
            routine(1, context as *mut c_void);
        }
        finish("suspended");
    });
    std::thread::spawn(move || {
        std::thread::sleep(SUSPEND_DEADLINE);
        late("did not finish suspending in time");
    });
}

/// Set in the environment of a relaunched `larp`: an inherited handle
/// of the process it replaces.
const RELAUNCHED_FROM: &str = "LARP_RELAUNCHED_FROM";

/// Starts `larp` again with `args` (after the title has suspended); the
/// new process waits until this one has ended.
pub(crate) fn relaunch(args: Vec<std::ffi::OsString>) {
    use windows_sys::Win32::Foundation::{DUPLICATE_SAME_ACCESS, DuplicateHandle, HANDLE};
    let mut me: HANDLE = std::ptr::null_mut();
    // SAFETY: an inheritable duplicate of our own process handle.
    let duplicated = unsafe {
        DuplicateHandle(
            GetCurrentProcess(),
            GetCurrentProcess(),
            GetCurrentProcess(),
            &mut me,
            0,
            1,
            DUPLICATE_SAME_ACCESS,
        )
    } != 0;
    let spawned = std::env::current_exe().and_then(|exe| {
        let mut command = std::process::Command::new(exe);
        command.args(&args);
        if duplicated {
            command.env(RELAUNCHED_FROM, (me as usize).to_string());
        }
        command.spawn()
    });
    match spawned {
        Ok(child) => tracing::info!(pid = child.id(), ?args, "relaunch: started"),
        Err(e) => tracing::warn!(%e, "relaunch: failed, the title just ends"),
    }
}

/// In a relaunched `larp`: waits (30 s at most) for the process it
/// replaces to be gone, so the two never share the title's files.
pub fn wait_for_previous() {
    use windows_sys::Win32::Foundation::{CloseHandle, HANDLE};
    use windows_sys::Win32::System::Threading::WaitForSingleObject;
    let Some(handle) = std::env::var(RELAUNCHED_FROM)
        .ok()
        .and_then(|h| h.parse::<usize>().ok())
    else {
        return;
    };
    // SAFETY: removing our own variable before any other thread reads it.
    unsafe { std::env::remove_var(RELAUNCHED_FROM) };
    let handle = handle as HANDLE;
    // SAFETY: the inherited process handle the previous process gave us.
    unsafe {
        WaitForSingleObject(handle, 30_000);
        CloseHandle(handle);
    }
}

fn end() {
    // Release stiff DualSense triggers and stop pad rumble before ending.
    super::gameinput::shutdown();
    // Compiled host pipelines kept for the next run.
    larp_gpu::pipeline::save_pipeline_cache();
    larp_gpu::dlss::nr::clean_exit(0);
    let switch = std::env::var_os("LARP_CLEAN_EXIT");
    let wine = larp_gpu::runs_under_wine();
    // Even without generated frames, Streamline may own the swap chain.
    let streamline = larp_gpu::streamline::active();
    let frame_generation = larp_gpu::dlssfg::running().is_some() || larp_gpu::dlssfg::xess_presents();
    let clean = clean_exit(switch.as_deref(), wine, streamline || frame_generation)
        && prepare_clean_exit();
    tracing::info!(
        wine, streamline, frame_generation, switch = ?switch,
        "title: calling {}",
        if clean { "ExitProcess" } else { "TerminateProcess" }
    );
    larp_core::logging::shutdown();
    if clean {
        // SAFETY: end this process normally so the Wine host exit handlers
        // can commit NVIDIA's driver shader cache (#3842).
        unsafe { windows_sys::Win32::System::Threading::ExitProcess(0) };
    }
    // SAFETY: ends this process, as the console ends a suspended title.
    unsafe { TerminateProcess(GetCurrentProcess(), 0) };
}

/// Whether `end` ends the process with `ExitProcess` (DLL teardown and,
/// under Wine, the host's exit handlers) instead of `TerminateProcess`.
/// `LARP_CLEAN_EXIT=1`/`0` decides; otherwise only under Wine, and not
/// with Streamline or frame generation (avoid DLL teardown under their threads).
fn clean_exit(env: Option<&std::ffi::OsStr>, wine: bool, teardown_risk: bool) -> bool {
    match env.and_then(|v| v.to_str()).map(str::trim) {
        Some("1") => true,
        Some("0") => false,
        _ => wine && !teardown_risk,
    }
}

/// How long `ExitProcess` may take before the watchdog ends the process
/// with `TerminateProcess`.
const CLEAN_EXIT_TIMEOUT: Duration = Duration::from_secs(20);

/// The watchdog delay: `LARP_CLEAN_EXIT_TIMEOUT_MS` in milliseconds, `0`
/// turns the watchdog off (`None`); unset or unparsable means the default.
fn clean_exit_timeout(env: Option<&std::ffi::OsStr>) -> Option<Duration> {
    match env.and_then(|v| v.to_str()).map(|v| v.trim().parse::<u64>()) {
        Some(Ok(0)) => None,
        Some(Ok(ms)) => Some(Duration::from_millis(ms)),
        _ => Some(CLEAN_EXIT_TIMEOUT),
    }
}

/// Hide the windows first because Wine can take a minute to exit. Count
/// visible windows, since an asynchronous hide request may still be pending.
fn prepare_clean_exit() -> bool {
    let visible_windows = hide_windows();
    let Some(timeout) = clean_exit_timeout(std::env::var_os("LARP_CLEAN_EXIT_TIMEOUT_MS").as_deref()) else {
        tracing::info!(visible_windows, "title: ExitProcess watchdog disabled");
        return true;
    };
    let timeout_ms = timeout.as_millis() as u64;
    match arm_exit_watchdog(timeout) {
        Ok(()) => {
            tracing::info!(visible_windows, timeout_ms, "title: ExitProcess watchdog started");
            true
        }
        Err(error) => {
            tracing::warn!(
                visible_windows, timeout_ms, %error,
                "title: ExitProcess watchdog failed to start, falling back to TerminateProcess"
            );
            false
        }
    }
}

/// Ends the process with `TerminateProcess` if `ExitProcess` has not
/// finished after `timeout`. This covers a stall before `ExitProcess` ends
/// the other threads (e.g. waiting for the loader lock); a stall after that
/// point also ends this thread, and only the hidden windows remain.
fn arm_exit_watchdog(timeout: Duration) -> std::io::Result<()> {
    std::thread::Builder::new()
        .name("larp: exit watchdog".into())
        .spawn(move || {
            std::thread::sleep(timeout);
            // Logging may already be down. Ignore errors from a closed stderr.
            use std::io::Write;
            let _ = writeln!(std::io::stderr(), "larp: clean exit timed out, calling TerminateProcess");
            // SAFETY: ends this process, as `end` does without a clean exit.
            unsafe { TerminateProcess(GetCurrentProcess(), 0) };
        })
        .map(drop)
}

/// Hides this process's visible top-level windows. Windows of other threads
/// are hidden asynchronously (their thread may be busy or blocked), so wait
/// a moment, bounded, for them to go. Returns how many were visible.
fn hide_windows() -> usize {
    use windows_sys::Win32::System::Threading::{GetCurrentProcessId, GetCurrentThreadId};
    unsafe extern "system" fn collect(hwnd: HWND, windows: LPARAM) -> i32 {
        let mut pid = 0u32;
        // SAFETY: `hwnd` comes from `EnumWindows`; `pid` is a local.
        unsafe { wm::GetWindowThreadProcessId(hwnd, &mut pid) };
        // SAFETY: as above.
        if pid == unsafe { GetCurrentProcessId() } && unsafe { wm::IsWindowVisible(hwnd) } != 0 {
            // SAFETY: `windows` is the `Vec` `hide_windows` passes below.
            unsafe { (*(windows as *mut Vec<HWND>)).push(hwnd) };
        }
        1
    }
    let mut windows: Vec<HWND> = Vec::new();
    // SAFETY: `collect` only pushes into `windows`, which outlives the call.
    unsafe { wm::EnumWindows(Some(collect), &mut windows as *mut Vec<HWND> as LPARAM) };
    // SAFETY: plain calls on window handles of this process.
    unsafe {
        let me = GetCurrentThreadId();
        for &hwnd in &windows {
            if wm::GetWindowThreadProcessId(hwnd, std::ptr::null_mut()) == me {
                wm::ShowWindow(hwnd, wm::SW_HIDE);
            } else {
                wm::ShowWindowAsync(hwnd, wm::SW_HIDE);
            }
        }
        let deadline = std::time::Instant::now() + Duration::from_millis(250);
        while windows.iter().any(|&hwnd| wm::IsWindowVisible(hwnd) != 0)
            && std::time::Instant::now() < deadline
        {
            std::thread::sleep(Duration::from_millis(10));
        }
    }
    windows.len()
}

#[cfg(test)]
mod exit_tests {
    use super::{CLEAN_EXIT_TIMEOUT, clean_exit, clean_exit_timeout};
    use std::ffi::OsStr;
    use std::time::Duration;

    #[test]
    fn clean_exit_only_under_wine_without_frame_generation() {
        assert!(clean_exit(None, true, false));
        assert!(!clean_exit(None, true, true));
        assert!(!clean_exit(None, false, false));
        assert!(!clean_exit(Some(OsStr::new("")), false, false));
    }

    #[test]
    fn clean_exit_switch_overrides_the_default() {
        assert!(clean_exit(Some(OsStr::new("1")), false, true));
        assert!(!clean_exit(Some(OsStr::new("0")), true, false));
        assert!(clean_exit(Some(OsStr::new("junk")), true, false));
    }

    #[test]
    fn clean_exit_timeout_parses_the_switch() {
        assert_eq!(clean_exit_timeout(None), Some(CLEAN_EXIT_TIMEOUT));
        assert_eq!(clean_exit_timeout(Some(OsStr::new("5000"))), Some(Duration::from_millis(5000)));
        assert_eq!(clean_exit_timeout(Some(OsStr::new(" 1500 "))), Some(Duration::from_millis(1500)));
        assert_eq!(clean_exit_timeout(Some(OsStr::new("0"))), None);
        assert_eq!(clean_exit_timeout(Some(OsStr::new(""))), Some(CLEAN_EXIT_TIMEOUT));
        assert_eq!(clean_exit_timeout(Some(OsStr::new("-1"))), Some(CLEAN_EXIT_TIMEOUT));
        assert_eq!(clean_exit_timeout(Some(OsStr::new("20s"))), Some(CLEAN_EXIT_TIMEOUT));
    }
}

pub(crate) fn module() -> HleModule {
    HleModule {
        name: "lifecycle",
        dlls: &[
            "api-ms-win-core-psm-appnotify-*",
            "ext-ms-win-rtcore-ntuser-window-*",
        ],
        exports: vec![
            hle_export!(RegisterAppStateChangeNotification),
            hle_export!(UnregisterAppStateChangeNotification),
            hle_export!(CreateWindowExW),
            hle_export!(CreateWindowExA),
        ],
    }
}

// Adapted from rinsrevenge's #385. The real shutdown path terminates
// the process, so only exercise it in a separately filtered test binary.
#[cfg(test)]
mod placement_tests {
    use super::*;

    /// LinkoArts 0.49.9: with LARP_KEEP_ACTIVE only the losing of the foreground and of the
    /// keyboard is kept from the title; activation and other messages pass.
    #[test]
    fn only_deactivation_is_kept_from_the_title() {
        assert!(swallowed_when_kept(wm::WM_ACTIVATEAPP, 0));
        assert!(!swallowed_when_kept(wm::WM_ACTIVATEAPP, 1));
        assert!(swallowed_when_kept(wm::WM_ACTIVATE, wm::WA_INACTIVE as usize));
        assert!(swallowed_when_kept(wm::WM_ACTIVATE, (7 << 16) | wm::WA_INACTIVE as usize));
        assert!(!swallowed_when_kept(wm::WM_ACTIVATE, wm::WA_ACTIVE as usize));
        assert!(!swallowed_when_kept(wm::WM_ACTIVATE, wm::WA_CLICKACTIVE as usize));
        assert!(swallowed_when_kept(wm::WM_KILLFOCUS, 0));
        assert!(!swallowed_when_kept(wm::WM_SETFOCUS, 0));
        assert!(!swallowed_when_kept(wm::WM_SIZE, 0));
    }

    /// LinkoArts 0.49.9: LARP_WINDOW_POS and LARP_WINDOW_DISPLAY as written, and a window
    /// centred in the asked monitor's work area, fitted when it is larger.
    #[test]
    fn the_asked_monitor_and_position_are_read_and_the_window_centred_there() {
        assert_eq!(position("1920,4"), Some((1920, 4)));
        assert_eq!(position(" -1280 , 0 "), Some((-1280, 0)));
        assert_eq!(position("1920"), None);
        assert_eq!(position("a,b"), None);
        assert_eq!(display_number("2"), Some(2));
        assert_eq!(display_number(" 1 "), Some(1));
        assert_eq!(display_number("0"), None);
        assert_eq!(display_number("two"), None);
        let name: Vec<u16> = r"\\.\DISPLAY2".encode_utf16().chain([0, 0, 0]).collect();
        assert_eq!(number_of_device(&name), Some(2));
        let other: Vec<u16> = "DISPLAY2".encode_utf16().collect();
        assert_eq!(number_of_device(&other), None);
        // Display 2 at 1920,4, 1920x1040 of work area; the title asks 3840x2160.
        let area = RECT { left: 1920, top: 4, right: 3840, bottom: 1044 };
        let (x, y, w, h) = centred(&area, 3840, 2160);
        assert!(w <= 1920 && h <= 1040 && (w * 9 - h * 16).abs() <= 16, "{w}x{h}");
        assert!(x >= 1920 && y >= 4 && x + w <= 3840 && y + h <= 1044, "{x},{y}");
        // One that fits keeps its size and is centred.
        assert_eq!(centred(&area, 1280, 720), (1920 + 320, 4 + 160, 1280, 720));
    }
}

#[cfg(test)]
mod close_tests {
    use super::*;
    use std::process::{Command, Stdio};
    use std::time::Instant;

    const CHILD: &str = "VODKA_TEST_WINDOW_LOST";

    #[test]
    fn lost_window_suspends_once_and_has_a_deadline() {
        let test = concat!(module_path!(), "::lost_window_suspends_once_and_has_a_deadline")
            .split_once("::")
            .unwrap()
            .1;
        if std::env::args().any(|arg| arg == test)
            && let Ok(mode) = std::env::var(CHILD)
        {
            extern "system" fn suspend(_: u8, _: *mut c_void) {
                eprintln!("entered suspend");
                if std::env::var(CHILD).as_deref() == Ok("stall") {
                    std::thread::sleep(SUSPEND_DEADLINE * 10);
                }
                eprintln!("returned from suspend");
            }
            assert!(matches!(mode.as_str(), "quick" | "stall"));
            let mut id = 0;
            assert_eq!(RegisterAppStateChangeNotification(Some(suspend), std::ptr::null_mut(), &mut id), 0);
            window_gone();
            window_gone();
            std::thread::sleep(SUSPEND_DEADLINE * 4);
            panic!("shutdown missed the deadline");
        }

        for mode in ["quick", "stall"] {
            let start = Instant::now();
            let mut child = Command::new(std::env::current_exe().unwrap())
                .args(["--exact", test, "--nocapture"])
                .env(CHILD, mode)
                .stdout(Stdio::null())
                .stderr(Stdio::piped())
                .spawn()
                .unwrap();
            while child.try_wait().unwrap().is_none() {
                if start.elapsed() > SUSPEND_DEADLINE * 6 {
                    let _ = child.kill();
                    let _ = child.wait();
                    panic!("window loss hung in {mode}");
                }
                std::thread::sleep(Duration::from_millis(20));
            }
            let result = child.wait_with_output().unwrap();
            assert!(result.status.success(), "{mode}: {result:?}");
            if mode == "stall" {
                assert!(start.elapsed() >= SUSPEND_DEADLINE, "shutdown cut short the suspend period");
            }
            let log = String::from_utf8_lossy(&result.stderr);
            assert_eq!(log.matches("entered suspend").count(), 1, "{mode}: {log}");
            assert_eq!(log.contains("returned from suspend"), mode == "quick", "{mode}: {log}");
        }
    }
}
