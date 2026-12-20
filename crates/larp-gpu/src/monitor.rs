//! The monitor's display modes: the sizes the Resolution option offers (those
//! of the primary display), the desktop's size it starts from, and the switch
//! of a monitor to the game's output size that the fullscreen window mode
//! makes (`host`'s display modes).
//!
//! The switch is `ChangeDisplaySettingsExW` with `CDS_FULLSCREEN`: a temporary
//! mode, which Windows takes back when the process ends, however it ends. The
//! swap chain is never put into DXGI's exclusive state: frame generation,
//! Streamline and the overlays keep the same flip-model window as borderless,
//! which then covers a monitor of the picture's own size.

use std::sync::{Mutex, OnceLock};

use windows::Win32::Foundation::HWND;
use windows::Win32::Graphics::Gdi::{
    CDS_FULLSCREEN, CDS_TEST, CDS_TYPE, ChangeDisplaySettingsExW, DEVMODEW, DISP_CHANGE_SUCCESSFUL,
    DM_DISPLAYFREQUENCY, DM_PELSHEIGHT, DM_PELSWIDTH, ENUM_CURRENT_SETTINGS,
    ENUM_DISPLAY_SETTINGS_MODE, ENUM_REGISTRY_SETTINGS, EnumDisplaySettingsW, GetMonitorInfoW,
    MONITOR_DEFAULTTONEAREST, MONITORINFO, MONITORINFOEXW, MonitorFromWindow,
};
use windows::core::PCWSTR;

/// One mode of a display: its size in pixels and its refresh rate in Hz.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Mode {
    pub width: u32,
    pub height: u32,
    pub hz: u32,
}

/// The mode of `modes` a monitor at `now` Hz is switched to for a picture of
/// `width` x `height`: that size at the same rate, else at its highest rate.
pub fn pick(modes: &[Mode], width: u32, height: u32, now: u32) -> Option<Mode> {
    let sized = modes
        .iter()
        .filter(|m| m.width == width && m.height == height);
    sized
        .clone()
        .find(|m| m.hz == now)
        .or_else(|| sized.max_by_key(|m| m.hz))
        .copied()
}

/// The primary display's modes, read once (the list does not change while the
/// game runs); empty if Windows gives none.
fn primary_modes() -> &'static [Mode] {
    static MODES: OnceLock<Vec<Mode>> = OnceLock::new();
    MODES.get_or_init(|| modes_of(PCWSTR::null()))
}

/// Whether the primary display has a mode of `width` x `height`. True when its
/// modes are not known (none read), so that nothing is taken away for that.
pub fn primary_has(width: u32, height: u32) -> bool {
    let modes = primary_modes();
    modes.is_empty() || modes.iter().any(|m| m.width == width && m.height == height)
}

/// The primary display's desktop size, as Windows keeps it for the desktop
/// (its registry settings): not the size a fullscreen switch put it at.
pub fn desktop() -> Option<(u32, u32)> {
    static DESKTOP: OnceLock<Option<(u32, u32)>> = OnceLock::new();
    *DESKTOP.get_or_init(|| {
        setting_of(PCWSTR::null(), ENUM_REGISTRY_SETTINGS).map(|m| (m.width, m.height))
    })
}

fn devmode() -> DEVMODEW {
    DEVMODEW {
        dmSize: size_of::<DEVMODEW>() as u16,
        ..Default::default()
    }
}

fn mode_of(d: &DEVMODEW) -> Mode {
    Mode {
        width: d.dmPelsWidth,
        height: d.dmPelsHeight,
        hz: d.dmDisplayFrequency,
    }
}

/// Every mode of the display `device` (null: the primary one).
fn modes_of(device: PCWSTR) -> Vec<Mode> {
    let mut modes = Vec::new();
    let mut d = devmode();
    let mut i = 0;
    // SAFETY: `d` is a DEVMODEW with its size set; `device` is null or a
    // display's name ending in a nul that outlives the call.
    while unsafe { EnumDisplaySettingsW(device, ENUM_DISPLAY_SETTINGS_MODE(i), &mut d) }.as_bool() {
        let m = mode_of(&d);
        if m.width > 0 && m.height > 0 && !modes.contains(&m) {
            modes.push(m);
        }
        i += 1;
    }
    modes
}

/// The display's current or registry mode (`which`).
fn setting_of(device: PCWSTR, which: ENUM_DISPLAY_SETTINGS_MODE) -> Option<Mode> {
    let mut d = devmode();
    // SAFETY: as in `modes_of`.
    unsafe { EnumDisplaySettingsW(device, which, &mut d) }
        .as_bool()
        .then(|| mode_of(&d))
}

/// The display (its name, nul-ended) `hwnd` is shown on.
fn device_of(hwnd: HWND) -> Option<[u16; 32]> {
    let mut info = MONITORINFOEXW::default();
    info.monitorInfo.cbSize = size_of::<MONITORINFOEXW>() as u32;
    // SAFETY: a query of our caller's window; `info` is a MONITORINFOEXW with
    // its size set, which GetMonitorInfoW fills through its MONITORINFO head.
    let known = unsafe {
        GetMonitorInfoW(
            MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST),
            (&raw mut info).cast::<MONITORINFO>(),
        )
    };
    known.as_bool().then_some(info.szDevice)
}

/// The display the fullscreen switch changed, while it is changed.
static SWITCHED: Mutex<Option<[u16; 32]>> = Mutex::new(None);

/// Why a monitor was not switched ([`switch_to`]).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum NotSwitched {
    /// The monitor the window is on is not known.
    NoMonitor,
    /// The monitor has no mode of that size.
    NoSuchMode,
    /// Windows refused the mode (its code).
    Refused(i32),
}

/// Switches the monitor `hwnd` is on to `width` x `height` (at its rate where
/// it has that size at it), as a temporary mode Windows takes back when the
/// process ends. Already at that size: nothing is changed. On the window's
/// thread: the change sends `WM_DISPLAYCHANGE`.
pub fn switch_to(hwnd: HWND, width: u32, height: u32) -> Result<Mode, NotSwitched> {
    let device = device_of(hwnd).ok_or(NotSwitched::NoMonitor)?;
    let name = PCWSTR(device.as_ptr());
    let now = setting_of(name, ENUM_CURRENT_SETTINGS).ok_or(NotSwitched::NoMonitor)?;
    if now.width == width && now.height == height {
        return Ok(now);
    }
    let mode = pick(&modes_of(name), width, height, now.hz).ok_or(NotSwitched::NoSuchMode)?;
    let mut d = devmode();
    d.dmPelsWidth = mode.width;
    d.dmPelsHeight = mode.height;
    d.dmDisplayFrequency = mode.hz;
    d.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_DISPLAYFREQUENCY;
    for flags in [CDS_FULLSCREEN | CDS_TEST, CDS_FULLSCREEN] {
        // SAFETY: `name` points into `device`, alive and nul-ended; `d` is a
        // DEVMODEW with its size and the fields named in `dmFields` set.
        let r = unsafe { ChangeDisplaySettingsExW(name, Some(&raw const d), None, flags, None) };
        if r != DISP_CHANGE_SUCCESSFUL {
            return Err(NotSwitched::Refused(r.0));
        }
    }
    *SWITCHED.lock().unwrap_or_else(|e| e.into_inner()) = Some(device);
    Ok(mode)
}

/// Puts back the desktop's mode of the monitor [`switch_to`] changed, if one is
/// changed. On the window's thread.
pub fn restore() {
    let Some(device) = SWITCHED.lock().unwrap_or_else(|e| e.into_inner()).take() else {
        return;
    };
    // SAFETY: `device` is the nul-ended name `switch_to` used; no DEVMODEW
    // and no flags put back the mode kept in the registry.
    let r =
        unsafe { ChangeDisplaySettingsExW(PCWSTR(device.as_ptr()), None, None, CDS_TYPE(0), None) };
    if r != DISP_CHANGE_SUCCESSFUL {
        tracing::warn!(
            code = r.0,
            "display mode: the monitor's desktop mode was not put back"
        );
    }
}

/// Whether [`switch_to`] has a monitor changed now.
pub fn switched() -> bool {
    SWITCHED.lock().unwrap_or_else(|e| e.into_inner()).is_some()
}

#[cfg(test)]
mod tests {
    use super::{Mode, pick};

    const fn m(width: u32, height: u32, hz: u32) -> Mode {
        Mode { width, height, hz }
    }

    #[test]
    fn the_switch_keeps_the_monitors_rate_where_the_size_has_it() {
        let modes = [
            m(2560, 1440, 60),
            m(2560, 1440, 144),
            m(1920, 1080, 60),
            m(1920, 1080, 144),
            m(1920, 1080, 120),
        ];
        assert_eq!(pick(&modes, 1920, 1080, 144), Some(m(1920, 1080, 144)));
        assert_eq!(pick(&modes, 1920, 1080, 60), Some(m(1920, 1080, 60)));
    }

    #[test]
    fn the_switch_takes_the_highest_rate_of_the_size_when_the_monitors_is_not_there() {
        let modes = [m(1920, 1080, 60), m(1920, 1080, 120), m(1280, 720, 60)];
        assert_eq!(pick(&modes, 1920, 1080, 165), Some(m(1920, 1080, 120)));
    }

    #[test]
    fn a_size_the_monitor_lacks_is_not_switched_to() {
        let modes = [m(1920, 1080, 60), m(1280, 720, 60)];
        assert_eq!(pick(&modes, 2560, 1440, 60), None);
    }
}
