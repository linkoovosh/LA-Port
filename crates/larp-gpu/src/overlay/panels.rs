//! How the painted panels look, from the settings menu (live) or the start
//! (`LARP_PANEL_*`, set by `larp run` from the menu's file): the corner a
//! picture painted for the corner sits in ([`super::show_painted_in_corner`]).
//!
//! LinkoArts' build keeps more here (how dark the shade behind its painted
//! performance panel is, its colour, its size and which of its parts show):
//! those are that panel's own, read by nothing else, and come with it. Until
//! then [`set`] says that their keys are not this module's. The size of the
//! layer's own performance panel is `super::ask_panel_scale`'s.

use std::sync::atomic::{AtomicU8, Ordering};

/// Corners 0–3 use bit 0 for right and bit 1 for bottom; 4 sits below the status bars.
static CORNER: AtomicU8 = AtomicU8::new(u8::MAX);
const BELOW_STATUS_BARS: u8 = 4;

fn var(key: &str) -> Option<String> {
    std::env::var(format!("LARP_{}", key.to_ascii_uppercase())).ok().filter(|v| !v.trim().is_empty())
}

fn corner_of(value: &str) -> u8 {
    match value.trim() {
        "top-right" | "right" => 1,
        "bottom-left" => 2,
        "bottom-right" => 3,
        "below-status-bars" => BELOW_STATUS_BARS,
        _ => 0,
    }
}

/// The placement selected in the menu, read from the environment on first use.
fn position() -> u8 {
    let mut c = CORNER.load(Ordering::Relaxed);
    if c == u8::MAX {
        c = corner_of(&var("panel_corner").unwrap_or_default());
        CORNER.store(c, Ordering::Relaxed);
    }
    c
}

/// Whether the panel is anchored to the right and bottom sides of the output.
pub fn sides() -> (bool, bool) {
    sides_of(position())
}

fn sides_of(position: u8) -> (bool, bool) {
    (position & 1 != 0, position & 2 != 0)
}

/// Sets an option of the panels by its key in the menu's file, at once.
/// False if the key is not one of theirs.
pub fn set(key: &str, value: &str) -> bool {
    match key {
        "panel_corner" => CORNER.store(corner_of(value), Ordering::Relaxed),
        _ => return false,
    }
    true
}

/// Places a panel at its saved screen position, limited to the available space.
pub(crate) fn place(panel: (u32, u32), output: (u32, u32), margin: u32) -> (u32, u32) {
    place_at(position(), panel, output, margin)
}

fn place_at(position: u8, (w, h): (u32, u32), (width, height): (u32, u32), margin: u32) -> (u32, u32) {
    let (room_x, room_y) = (width.saturating_sub(w), height.saturating_sub(h));
    if position == BELOW_STATUS_BARS {
        // Match the default HUD's left inset and leave a gap below the status bars.
        let x = width.div_ceil(60);
        let y = (u64::from(height) * 7).div_ceil(48) as u32;
        return (x.min(room_x), y.min(room_y));
    }
    let (right, bottom) = sides_of(position);
    let x = if right { room_x.saturating_sub(margin) } else { margin.min(room_x) };
    let y = if bottom { room_y.saturating_sub(margin) } else { margin.min(room_y) };
    (x, y)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn below_status_bars_scales_and_stays_on_screen() {
        let position = corner_of("below-status-bars");
        assert_eq!(place_at(position, (350, 48), (2560, 1440), 22), (43, 210));
        assert_eq!(place_at(position, (260, 36), (1920, 1080), 16), (32, 158));
        assert_eq!(place_at(position, (399, 195), (400, 200), 3), (1, 5));
        assert_eq!(place_at(position, (400, 200), (320, 180), 3), (0, 0));
    }

    #[test]
    fn corner_presets_keep_their_margins() {
        assert_eq!(place_at(corner_of("top-left"), (350, 48), (2560, 1440), 22), (22, 22));
        assert_eq!(place_at(corner_of("top-right"), (350, 48), (2560, 1440), 22), (2188, 22));
        assert_eq!(place_at(corner_of("bottom-left"), (350, 48), (2560, 1440), 22), (22, 1370));
        assert_eq!(place_at(corner_of("bottom-right"), (350, 48), (2560, 1440), 22), (2188, 1370));
    }

    /// Only the corner is kept here: the other keys of LinkoArts' menu
    /// (`panel_opacity`, `panel_color`, `panel_small_detail`, and
    /// `panel_scale`, which is the layer's own setting) are not taken, so
    /// that the menu does not offer what nothing reads.
    #[test]
    fn only_the_corner_is_one_of_the_panels_keys() {
        for key in ["panel_opacity", "panel_color", "panel_small_detail", "panel_scale", "panel_shown", ""] {
            assert!(!set(key, "1"), "{key}");
        }
    }
}
