//! AMD's FidelityFX runtime for FSR upscaling and FSR frame generation, fetched from AMD's own
//! GitHub as NVIDIA's files are (`streamline.rs`).
//!
//! Players' reports of 14 Dec 2026 all said "FSR not there: LARP_FSR_PATH unset (and no fsr\
//! folder beside the executable)" and "frame generation by FSR not there: AMD's FidelityFX runtime
//! is not there": the build loads AMD's loader `amd_fidelityfx_loader_dx12.dll` from the folder
//! `LARP_FSR_PATH` names, and the upscaler's and frame generation's libraries beside it
//! (larp-gpu `ffx.rs`), and nothing put them there. These are the signed DLLs of AMD's FidelityFX
//! SDK v2.4.0 (`Kits/FidelityFX/signedbin`), the same three, of the same SHA-256, larp's own
//! Linux setup fetches; each is taken only of its size and SHA-256, and AMD's licence and
//! third-party notice go beside them. The folder is the launcher's, by SDK version, so an update
//! of the build does not fetch them again.

use std::fs;
use std::io::{Read, Write};
use std::path::{Path, PathBuf};
use std::sync::{Arc, Mutex};
use std::time::Duration;

use crate::notify::Ctx;

/// The SDK release the files come from.
pub(crate) const VERSION: &str = "v2.4.0";
const BASE: &str =
    "https://raw.githubusercontent.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/v2.4.0/";

/// A file of the runtime: its name here, its path in AMD's repository, its size and SHA-256.
pub(crate) struct File {
    pub name: &'static str,
    path: &'static str,
    pub size: u64,
    pub sha256: &'static str,
}

/// The runtime: the loader, FSR's upscaler and frame generation (what the build loads), then
/// AMD's licence and its third-party notice, kept beside them.
pub(crate) const FILES: [File; 5] = [
    File {
        name: "amd_fidelityfx_loader_dx12.dll",
        path: "Kits/FidelityFX/signedbin/amd_fidelityfx_loader_dx12.dll",
        size: 39_184,
        sha256: "e2191d3c0828be45eb8affd4e3ec0378f2293adc345b772a7170edcf3b021ecb",
    },
    File {
        name: "amd_fidelityfx_upscaler_dx12.dll",
        path: "Kits/FidelityFX/signedbin/amd_fidelityfx_upscaler_dx12.dll",
        size: 57_664_272,
        sha256: "aad4fccccb29084a655f9a4f9f613bd22c8c03fb4a0f8840148cc6543b4ccace",
    },
    File {
        name: "amd_fidelityfx_framegeneration_dx12.dll",
        path: "Kits/FidelityFX/signedbin/amd_fidelityfx_framegeneration_dx12.dll",
        size: 29_679_376,
        sha256: "e6843252f58b0341a0d80f6a20bc0d840643ee95bc48c22cac08745344577bb6",
    },
    File {
        name: "LICENSE-AMD-FidelityFX.md",
        path: "docs/license.md",
        size: 65_681,
        sha256: "410f9c138e766e846acf2dc93db768198def0293a017d7e3296815b451688dbe",
    },
    File {
        name: "THIRD-PARTY-NOTICES-AMD-FidelityFX.md",
        path: "3rdpartynotice.md",
        size: 2_519,
        sha256: "3b69b1a1011622557a81b55a9a211dd797d01b8160924a5ec51b4c3432d33a4f",
    },
];

/// All of the runtime's bytes.
fn total() -> u64 {
    FILES.iter().map(|f| f.size).sum()
}

/// Whether the runtime is in `dir`: every file there, of its size. (Its SHA-256 was checked as it
/// came in; a file of another size is one to fetch again.)
pub(crate) fn ready(dir: &Path) -> bool {
    FILES
        .iter()
        .all(|f| fs::metadata(dir.join(f.name)).is_ok_and(|m| m.len() == f.size))
}

/// The download's state for the window, as NVIDIA's (`streamline::Fetch`).
#[derive(Clone, Debug, Default)]
pub(crate) struct Fetch {
    pub busy: bool,
    pub status: Option<String>,
    pub got: u64,
    pub total: u64,
}

pub(crate) type Shared = Arc<Mutex<Fetch>>;

fn lock(state: &Shared) -> std::sync::MutexGuard<'_, Fetch> {
    state
        .lock()
        .unwrap_or_else(|poisoned| poisoned.into_inner())
}

/// Starts the fetch into `dir` on its own thread, unless one runs already.
pub(crate) fn start(state: &Shared, ctx: &Ctx, dir: PathBuf) {
    {
        let mut fetch = lock(state);
        if fetch.busy {
            return;
        }
        *fetch = Fetch {
            busy: true,
            status: Some(msg_str!("Connecting to GitHub…").to_string()),
            got: 0,
            total: total(),
        };
    }
    let (state, ctx) = (state.clone(), ctx.clone());
    std::thread::spawn(move || {
        let progress = |got: u64| {
            lock(&state).got = got;
            ctx.request_repaint();
        };
        let outcome = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| {
            fetch_into(&dir, &|path| download(&format!("{BASE}{path}")), &progress)
        }));
        let status = match outcome {
            Ok(Ok(())) => msg!(
                "AMD's FSR files are ready in {dir}.",
                dir = dir.display().to_string()
            ),
            Ok(Err(error)) => error,
            Err(_) => {
                msg_str!("Getting AMD's FSR files stopped unexpectedly: nothing kept.").to_string()
            }
        };
        {
            let mut fetch = lock(&state);
            fetch.busy = false;
            fetch.status = Some(status);
        }
        ctx.request_repaint();
    });
}

/// A file of AMD's repository, as a stream.
fn download(url: &str) -> Result<Box<dyn Read + Send>, String> {
    let agent = ureq::AgentBuilder::new()
        .timeout_connect(Duration::from_secs(20))
        .timeout_read(Duration::from_secs(60))
        .user_agent(crate::brand::USER_AGENT)
        .build();
    let response = agent
        .get(url)
        .call()
        .map_err(|error| msg!("AMD's FSR files could not be downloaded: {error}"))?;
    Ok(Box::new(response.into_reader()))
}

/// Opens a file of AMD's repository by its path there, as a stream.
type Open = dyn Fn(&str) -> Result<Box<dyn Read + Send>, String>;

/// Puts each file of [`FILES`] not there yet into `dir`, from `open` (its path in AMD's
/// repository), checked for its size and SHA-256 as it comes in; a wrong or broken one leaves
/// nothing behind. `progress` gets the bytes of all the files so far.
fn fetch_into(dir: &Path, open: &Open, progress: &dyn Fn(u64)) -> Result<(), String> {
    fs::create_dir_all(dir).map_err(|error| {
        msg!(
            "Could not create {dir}: {error}. Nothing was kept.",
            dir = dir.display().to_string()
        )
    })?;
    let mut done = 0u64;
    for file in &FILES {
        let to = dir.join(file.name);
        if fs::metadata(&to).is_ok_and(|m| m.len() == file.size) {
            done += file.size;
            progress(done);
            continue;
        }
        let part = dir.join(format!("{}.part", file.name));
        let result = copy_checked(file, open(file.path)?, &part, &|got| progress(done + got));
        match result.and_then(|()| {
            fs::rename(&part, &to)
                .map_err(|error| msg!("AMD's FSR files could not be kept: {error}"))
        }) {
            Ok(()) => done += file.size,
            Err(error) => {
                let _ = fs::remove_file(&part);
                return Err(error);
            }
        }
    }
    Ok(())
}

/// `file` from `source` into `part`, checked for its size and SHA-256.
fn copy_checked(
    file: &File,
    source: Box<dyn Read + Send>,
    part: &Path,
    progress: &dyn Fn(u64),
) -> Result<(), String> {
    let mut out = fs::File::create(part)
        .map_err(|error| msg!("AMD's FSR files could not be kept: {error}"))?;
    let mut reader = source.take(file.size + 1);
    let mut hash = ring::digest::Context::new(&ring::digest::SHA256);
    let mut got = 0u64;
    let mut buffer = vec![0u8; 256 * 1024];
    loop {
        let n = reader
            .read(&mut buffer)
            .map_err(|error| msg!("AMD's FSR files could not be downloaded: {error}"))?;
        if n == 0 {
            break;
        }
        got += n as u64;
        if got > file.size {
            break;
        }
        hash.update(&buffer[..n]);
        out.write_all(&buffer[..n])
            .map_err(|error| msg!("AMD's FSR files could not be kept: {error}"))?;
        progress(got);
    }
    let sum: String = hash
        .finish()
        .as_ref()
        .iter()
        .map(|b| format!("{b:02x}"))
        .collect();
    if got != file.size || sum != file.sha256 {
        return Err(msg!(
            "{name} from AMD's GitHub did not match its size and checksum: nothing kept.",
            name = file.name
        ));
    }
    out.flush()
        .map_err(|error| msg!("AMD's FSR files could not be kept: {error}"))
}

#[cfg(test)]
mod tests {
    use super::*;

    /// A stand-in for AMD's repository: each path gives `bytes(path)`.
    fn files_of(
        bytes: impl Fn(&str) -> Vec<u8> + Send + Sync + 'static,
    ) -> impl Fn(&str) -> Result<Box<dyn Read + Send>, String> {
        move |path| Ok(Box::new(std::io::Cursor::new(bytes(path))) as Box<dyn Read + Send>)
    }

    #[test]
    fn the_runtime_is_amds_three_dlls_of_sdk_2_4_0_with_its_licence() {
        let names: Vec<&str> = FILES.iter().map(|f| f.name).collect();
        // What larp-gpu ffx.rs loads: the loader, and the two effect libraries beside it.
        assert_eq!(
            &names[..3],
            [
                "amd_fidelityfx_loader_dx12.dll",
                "amd_fidelityfx_upscaler_dx12.dll",
                "amd_fidelityfx_framegeneration_dx12.dll"
            ]
        );
        assert!(names.iter().any(|n| n.starts_with("LICENSE")));
        for f in &FILES {
            assert_eq!(f.sha256.len(), 64);
            assert!(f
                .sha256
                .bytes()
                .all(|b| b.is_ascii_hexdigit() && !b.is_ascii_uppercase()));
            assert!(f.size > 0);
        }
        assert!(BASE.contains(VERSION));
    }

    #[test]
    fn a_wrong_file_is_never_kept_and_none_is_fetched_twice() {
        let dir = std::env::temp_dir().join(format!("linko-ffx-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        // A file of the right size but other bytes: refused, nothing left, not even the part.
        let wrong = files_of(|path| {
            let f = FILES.iter().find(|f| f.path == path).unwrap();
            vec![b'x'; f.size as usize]
        });
        let error = fetch_into(&dir, &wrong, &|_| {}).unwrap_err();
        assert!(error.contains("amd_fidelityfx_loader_dx12.dll"), "{error}");
        assert!(!ready(&dir));
        assert_eq!(std::fs::read_dir(&dir).unwrap().count(), 0);
        // A broken download (too short): refused the same way.
        let short = files_of(|_| b"MZ".to_vec());
        assert!(fetch_into(&dir, &short, &|_| {}).is_err());
        assert_eq!(std::fs::read_dir(&dir).unwrap().count(), 0);
        // Files already there of their size are not asked for again.
        for f in &FILES {
            std::fs::write(dir.join(f.name), vec![0u8; f.size as usize]).unwrap();
        }
        assert!(ready(&dir));
        let never = |_: &str| -> Result<Box<dyn Read + Send>, String> { Err("asked".into()) };
        let seen = std::sync::Mutex::new(0u64);
        fetch_into(&dir, &never, &|got| *seen.lock().unwrap() = got).unwrap();
        assert_eq!(*seen.lock().unwrap(), total());
        // One of another size: not ready.
        std::fs::write(dir.join(FILES[1].name), b"short").unwrap();
        assert!(!ready(&dir));
        std::fs::remove_dir_all(&dir).unwrap();
    }
}
