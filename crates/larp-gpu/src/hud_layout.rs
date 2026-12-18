//! What the title's interface is laid out on, for the input side (`larp_hle`'s map mouse and
//! settings): this runtime has no virtual HUD.
//!
//! LinkoArts 0.48.35 could give the title a "virtual HUD": a stage of the layer's own size, which
//! the title laid its interface out on and the layer then placed in the picture
//! (`LARP_EXPERIMENTAL_VIRTUAL_HUD`), and a placement and scale of the minimap. Its input code asks
//! here whether that is on and which stage is in force. None of it is in this runtime: the title's
//! interface is the title's own plane, drawn over the whole picture (`crate::planes`), and where a
//! size the title does not list is asked for, `larp-ultrawide`'s patches lay it out for that size
//! (its `hud_scale` is that mod's own option, read at the start). So every answer here is the
//! plain one, and there is nothing to ask for: the old build's `ask_placement` and `ask_scale`
//! have no counterpart, since nothing here could take what they are given.

/// Whether the experimental virtual HUD is on: never, this runtime has none.
pub fn virtual_hud() -> bool {
    false
}

/// Whether a change of the virtual HUD's stage is taken while the title runs: never.
pub fn live() -> bool {
    false
}

/// The virtual HUD's stage in force: none.
pub fn active_virtual_size() -> Option<(u32, u32)> {
    None
}

/// The virtual HUD's stage chosen for this run for a native `output`: none.
pub fn selected_virtual_size(_output: (u32, u32)) -> Option<(u32, u32)> {
    None
}

#[cfg(test)]
mod tests {
    use super::*;

    /// Whoever asks is told there is no virtual HUD, in every answer alike.
    #[test]
    fn there_is_no_virtual_hud() {
        assert!(!virtual_hud());
        assert!(!live());
        assert_eq!(active_virtual_size(), None);
        for output in [(3440, 1440), (3840, 2160), (0, 0)] {
            assert_eq!(selected_virtual_size(output), None);
        }
    }
}
