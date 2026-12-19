// Ported from the author's own panels for VIctory and Darner (their `hud.rs`): the palette.
//! What a painted panel is drawn from: the figures of the moment ([`Snapshot`]) and the palette.

/// The figures a painted panel is drawn from, taken at each refresh of the performance panel
/// from what its sampler measured (`super::super::perf`).
#[derive(Clone, Copy, Debug, PartialEq)]
pub(in crate::overlay) struct Snapshot {
    /// The title's frame rate over the last second, and its frame time (ms).
    pub(in crate::overlay) fps: f64,
    pub(in crate::overlay) frame_ms: f64,
    /// The rate of the slowest hundredth of the last minute's frames, once enough are counted.
    pub(in crate::overlay) low1_fps: Option<f64>,
    /// The frames a second the screen shows while frame generation runs (generated ones
    /// included).
    pub(in crate::overlay) shown_fps: Option<f64>,
}

// Palette (sRGB 0..255), the settings menu's.
pub(super) const O_WHITE: [u8; 3] = [255, 255, 255];
pub(super) const O_LABEL: [u8; 3] = [213, 162, 212];
pub(super) const O_CYAN: [u8; 3] = [253, 116, 175];
