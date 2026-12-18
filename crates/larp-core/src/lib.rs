//! Shared plumbing for every larp crate and tool.
//!
//! * [`config`]: where the user's files live (never inside the repository).
//! * [`policy`]: the runtime half of rule #1, refusing to write
//!   game-derived data into the source tree.
//! * [`logging`]: one tracing setup for all binaries.
//! * [`i18n`]: the display language of the build's own text (`locales/`).
//! * [`linko`]: LinkoArts Launcher's names for the runner's switches.
//! * [`out`]: console lines that do not panic when they cannot be written.
//! * [`runinfo`]: facts about the run that the log's summaries repeat.
//! * [`wine`]: whether the process runs under Wine.

pub mod config;
pub mod i18n;
pub mod linko;
pub mod logging;
pub mod out;
pub mod pad;
pub mod policy;
pub mod runinfo;
pub mod switch;
pub mod wine;

pub use config::Config;
pub use policy::{PolicyError, ensure_outside_repo};

/// The native output size (other than the title's 16:9 sizes) the runner chose and verified
/// before GPU startup; unset while the title presents at one of its own sizes. Set once, by the
/// runner only: nothing in the libraries sets it.
pub static NATIVE_OUTPUT: std::sync::OnceLock<(u32, u32)> = std::sync::OnceLock::new();

/// Temporary test directory. Never remove a pre-existing folder.
#[cfg(test)]
struct Scratch(std::path::PathBuf);

#[cfg(test)]
impl Scratch {
    fn new(name: &str) -> Self {
        let path = std::env::temp_dir().join(format!("larp-core-{name}-{}", std::process::id()));
        std::fs::create_dir(&path).unwrap();
        Self(path)
    }
}

#[cfg(test)]
impl Drop for Scratch {
    fn drop(&mut self) {
        let _ = std::fs::remove_dir_all(&self.0);
    }
}
