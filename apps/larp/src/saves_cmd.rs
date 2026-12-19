//! `vodka saves`: list the title's saves, back them up, and move them between
//! PC ports of the title, which all keep them in one layout
//! (`larp_hle::modules::xgamesave::transfer`). Nothing here removes or
//! changes an existing file, and a save's sealed body is only ever copied.

use std::path::{Path, PathBuf};

use anyhow::{Context, Result};
use clap::{Args, Subcommand};
use larp_hle::modules::xgamesave::transfer::{self, Entry, HeaderError, Request, Selection, State};

#[derive(Subcommand)]
pub enum SavesCommand {
    /// List the save containers: name, live version, size; for story saves
    /// also title, local time, completion and format.
    List {
        #[command(flatten)]
        ours: Ours,
    },
    /// Copy every container's live version into a new folder
    /// `save-backups\<YYYY-MM-DD_HH-MM-SS>` beside the saves, verified file
    /// by file. An existing backup is never written to.
    Backup {
        #[command(flatten)]
        ours: Ours,
        /// Keep the backup under this folder instead.
        #[arg(long, value_name = "DIR")]
        to: Option<PathBuf>,
    },
    /// Bring saves of another PC port into ours, each as a new version; the
    /// versions already there stay, and ours are backed up first.
    Import {
        /// The other port's data folder (it holds `7952987A\saves`), or a
        /// saves folder itself (a profile's `saves-<NAME>`, a backup's).
        #[arg(long, value_name = "DIR")]
        from: PathBuf,
        #[command(flatten)]
        pick: Pick,
        #[command(flatten)]
        ours: Ours,
    },
    /// Write our saves into a data folder another PC port reads
    /// (`<DIR>\7952987A\saves\…`), each as a new version there.
    Export {
        /// The data folder to write; saves already there are backed up first.
        #[arg(long, value_name = "DIR")]
        to: PathBuf,
        #[command(flatten)]
        pick: Pick,
        #[command(flatten)]
        ours: Ours,
    },
}

#[derive(Args)]
pub struct Ours {
    /// The data folder to work on instead of this install's
    /// (`LARP_DATA_DIR`): one that holds `7952987A\saves`, or a saves folder.
    #[arg(long, value_name = "DIR")]
    data: Option<PathBuf>,
    /// The saves profile to work on: `saves-<NAME>` beside the usual `saves`
    /// (online play keeps its own). Default: `LARP_SAVES_PROFILE` as the game
    /// reads it, else the usual saves; empty for the usual saves. Not used
    /// when --data names a saves folder itself.
    #[arg(long, value_name = "NAME")]
    profile: Option<String>,
}

#[derive(Args, Default)]
pub struct Pick {
    /// A container to move, by name, e.g. SARC0003 (SARC0015 is the
    /// autosave). May be given more than once.
    #[arg(long, value_name = "NAME")]
    slot: Vec<String>,
    /// Every story save (SARC*). Also what is moved when no slot is named.
    #[arg(long)]
    all_story: bool,
    /// The profile containers (all that are not story saves), too.
    #[arg(long)]
    with_profile: bool,
    /// Show what would be written; write nothing, make no backup.
    #[arg(long)]
    dry_run: bool,
    /// Go on although the game is running (vodka.exe, LinkoArts-VI.exe, larp.exe).
    #[arg(long)]
    force: bool,
}

pub fn run(command: SavesCommand) -> Result<()> {
    let lines = match command {
        SavesCommand::List { ours } => list(&ours.source()?)?,
        SavesCommand::Backup { ours, to } => backup(&ours.source()?, to.as_deref())?,
        SavesCommand::Import { from, pick, ours } => {
            let from = transfer::locate(&from, None).with_context(|| no_saves(&from, None))?;
            carry("import", &from, &ours.destination()?, &pick, &transfer::game_processes())?
        }
        SavesCommand::Export { to, pick, ours } => {
            let to = transfer::destination(&to, None);
            carry("export", &ours.source()?, &to, &pick, &transfer::game_processes())?
        }
    };
    for line in lines {
        println!("{line}");
    }
    Ok(())
}

fn no_saves(dir: &Path, profile: Option<&str>) -> String {
    let folder = larp_hle::runtime::saves_folder(profile);
    let dir = dir.display();
    format!("no saves in {dir}: it holds neither 7952987A\\{folder} nor <user>\\<configuration>")
}

impl Ours {
    /// The saves profile: the one asked for (an empty name is none), else the
    /// one the runtime would take from the environment.
    fn profile(&self) -> Option<String> {
        match &self.profile {
            Some(name) => Some(name.trim().to_owned()).filter(|name| !name.is_empty()),
            None => larp_hle::runtime::saves_profile(),
        }
    }

    /// The saves folder the runtime uses for the title in the data directory.
    fn install(&self) -> Result<PathBuf> {
        let data = larp_core::Config::load()?.data_dir;
        Ok(transfer::saves_in(&data, self.profile().as_deref()))
    }

    /// Saves to read: they have to be there if a folder is named.
    fn source(&self) -> Result<PathBuf> {
        let profile = self.profile();
        match &self.data {
            Some(dir) => transfer::locate(dir, profile.as_deref())
                .with_context(|| no_saves(dir, profile.as_deref())),
            None => self.install(),
        }
    }

    /// Saves to write: a named data folder without saves gets them.
    fn destination(&self) -> Result<PathBuf> {
        match &self.data {
            Some(dir) => Ok(transfer::destination(dir, self.profile().as_deref())),
            None => self.install(),
        }
    }
}

fn list(saves: &Path) -> Result<Vec<String>> {
    let found = transfer::scan(saves)?;
    let mut lines = vec![format!("saves: {}", saves.display())];
    let mut provider = None;
    for entry in &found.entries {
        if provider != Some((&entry.user, &entry.config)) {
            provider = Some((&entry.user, &entry.config));
            lines.push(format!("{}\\{}", entry.user, entry.config));
        }
        lines.push(entry_line(entry));
    }
    for old in &found.legacy {
        lines.push(format!("old layout, converted when the game starts: {}", old.display()));
    }
    let bytes: u64 = found.entries.iter().filter_map(Entry::live).map(|v| v.bytes()).sum();
    lines.push(match found.entries.len() {
        0 => "no saves".to_owned(),
        n => format!("{n} containers, {bytes} bytes"),
    });
    Ok(lines)
}

fn entry_line(entry: &Entry) -> String {
    let mut line = format!("  {:<12}", entry.name);
    let live = match &entry.state {
        State::Live(live) => live,
        State::Incomplete => {
            return format!("{line}  v{} incomplete, no complete version", entry.highest);
        }
        State::Unreadable(why) => return format!("{line}  unreadable: {why}"),
    };
    // The runtime passes over a broken newer version and loads this one.
    match entry.incomplete.first() {
        Some(newer) => line.push_str(&format!("  v{newer} incomplete, live v{}", live.number)),
        None => line.push_str(&format!("  v{}", live.number)),
    }
    line.push_str(&format!("  {} bytes", live.bytes()));
    if !entry.story() {
        return line;
    }
    match live.header() {
        Ok(Ok(header)) => {
            let time = transfer::local_time(header.time).unwrap_or_else(|| "-".to_owned());
            let console = if header.is_pc() { "" } else { " (console save)" };
            line.push_str(&format!(
                "  {:?}  {time}  {:.1}%  ASAV v{}{console}",
                header.title, header.percent, header.version
            ));
        }
        Ok(Err(HeaderError::BadMagic)) => line.push_str("  no ASAV header"),
        Ok(Err(HeaderError::TooShort)) => line.push_str("  header cut short"),
        Err(e) => line.push_str(&format!("  header unreadable: {e}")),
    }
    line
}

fn backup(saves: &Path, to: Option<&Path>) -> Result<Vec<String>> {
    Ok(backup_lines(&transfer::backup(saves, to)?))
}

fn backup_lines(done: &transfer::Backup) -> Vec<String> {
    let mut lines = vec![format!("backup: {}", done.folder.display())];
    for copied in &done.copied {
        let version = copied.version.map_or_else(|| "as it is".to_owned(), |n| format!("v{n}"));
        let note = copied.note.map(|note| format!("  ({note})")).unwrap_or_default();
        lines.push(format!(
            "  {:<12}  {version}  {} files  {} bytes{note}",
            copied.name, copied.files, copied.bytes
        ));
    }
    for left in &done.left {
        lines.push(format!("  left out {left}"));
    }
    lines.push(format!("{} files, {} bytes copied and verified", done.files(), done.bytes()));
    lines
}

/// An import or an export: the same move, from one saves folder to another.
fn carry(verb: &str, from: &Path, to: &Path, pick: &Pick, running: &[String]) -> Result<Vec<String>> {
    let selection = Selection {
        slots: pick.slot.clone(),
        all_story: pick.all_story,
        with_profile: pick.with_profile,
    };
    let request = Request { from, to, selection: &selection, dry_run: pick.dry_run, force: pick.force, running };
    let done = transfer::transfer(&request).map_err(|error| {
        let stopped = match &error {
            transfer::Error::Refused(_) => format!("{verb} refused; no existing file was changed"),
            // Past the checks: some containers may have their new version.
            _ => format!(
                "{verb} stopped part-way; no existing file was changed, and what the \
                 destination held is under {}",
                to.with_file_name(transfer::BACKUPS).display()
            ),
        };
        anyhow::Error::new(error).context(stopped)
    })?;
    let mut lines = vec![format!("{verb}: {} -> {}", from.display(), to.display())];
    for step in &done.steps {
        let was = step.replaces.map_or_else(|| "new".to_owned(), |n| format!("live was v{n}, kept"));
        lines.push(format!(
            "  {:<12}  source v{} -> v{} ({was})  {} blobs  {} bytes",
            step.name, step.source, step.version, step.blobs, step.bytes
        ));
    }
    for skipped in &done.skipped {
        lines.push(format!("  skipped {skipped}"));
    }
    // `seed_profile` of the runtime: a profile is the package's base, by its version.
    if let Some(profile) = transfer::profile_of(to) {
        lines.push(format!(
            "note: {profile} is a saves profile; the game puts it back to the package's base \
             when the base's version differs from its base-version.txt"
        ));
    }
    if !done.written {
        if !running.is_empty() {
            lines.push(format!("note: {} is running; close it before the real run", running.join(", ")));
        }
        lines.push("dry run: nothing written".to_owned());
        return Ok(lines);
    }
    match &done.backup {
        Some(kept) => {
            lines.push(format!(
                "backup of the destination: {} ({} files, {} bytes, verified)",
                kept.folder.display(),
                kept.files(),
                kept.bytes()
            ));
            // The runtime keeps one version of a container; the backup keeps the rest.
            lines.push("note: the game drops a container's older versions when it next loads it".to_owned());
        }
        None => lines.push("no backup: the destination held no saves".to_owned()),
    }
    lines.push(format!("containers written and read back: {}", done.steps.len()));
    Ok(lines)
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::{Cli, Command};
    use clap::Parser as _;
    use clap::error::ErrorKind;
    use std::fs;

    const PROVIDER: &str = "0009000000000001/00000000-0000-0000-0000-00007952987a";

    /// A folder of this test's own in the system's temporary directory.
    struct Scratch(PathBuf);

    impl Scratch {
        fn new(name: &str) -> Self {
            let unique = std::time::SystemTime::now()
                .duration_since(std::time::UNIX_EPOCH)
                .unwrap()
                .as_nanos();
            let path = std::env::temp_dir().join(format!("vodka-saves-{name}-{}-{unique}", std::process::id()));
            fs::create_dir(&path).unwrap();
            Self(path)
        }
    }

    impl Drop for Scratch {
        fn drop(&mut self) {
            let _ = fs::remove_dir_all(&self.0);
        }
    }

    /// The folder of a version, by the layout's rules and nothing of ours:
    /// the name (plain here), `~`, and its 64-bit FNV-1a hash.
    fn version_dir(data: &Path, name: &str, version: u64) -> PathBuf {
        let hash = name
            .bytes()
            .fold(0xcbf2_9ce4_8422_2325_u64, |h, b| (h ^ u64::from(b)).wrapping_mul(0x100_0000_01b3));
        data.join("7952987A/saves")
            .join(PROVIDER)
            .join(format!("{name}~{hash:016x}"))
            .join(format!("v{version}"))
    }

    /// A version as another port leaves it on disk, written byte by byte.
    fn write_version(data: &Path, name: &str, version: u64, blobs: &[(&str, &[u8])]) {
        let dir = version_dir(data, name, version);
        fs::create_dir_all(&dir).unwrap();
        let mut manifest = Vec::new();
        for text in [name, ""].into_iter().chain(blobs.iter().map(|(blob, _)| *blob)) {
            manifest.extend_from_slice(&(text.len() as u32).to_le_bytes());
            manifest.extend_from_slice(text.as_bytes());
        }
        for (i, (_, data)) in blobs.iter().enumerate() {
            fs::write(dir.join(i.to_string()), data).unwrap();
        }
        fs::write(dir.join("blobs"), (blobs.len() as u32).to_le_bytes()).unwrap();
        fs::write(dir.join("manifest"), manifest).unwrap();
    }

    fn story(version: u32, title: &str, percent: f32) -> Vec<u8> {
        let mut blob = vec![0_u8; 0x170];
        blob[..4].copy_from_slice(b"ASAV");
        blob[0x04..0x08].copy_from_slice(&version.to_le_bytes());
        blob[0x14..0x18].copy_from_slice(&0x170_u32.to_le_bytes());
        blob[0x20..0x28].copy_from_slice(&1_766_000_000_u64.to_le_bytes());
        for (i, unit) in title.encode_utf16().enumerate() {
            blob[0x28 + 2 * i..][..2].copy_from_slice(&unit.to_le_bytes());
        }
        blob[0x158..0x15c].copy_from_slice(&percent.to_le_bytes());
        blob.extend_from_slice(b"sealed body");
        blob
    }

    fn saves(cli: Cli) -> SavesCommand {
        match cli.command {
            Command::Saves { command } => command,
            _ => panic!("not the saves command"),
        }
    }

    #[test]
    fn the_saves_commands_take_their_flags() {
        let import = Cli::try_parse_from([
            "vodka", "saves", "import", "--from", "other", "--slot", "SARC0003", "--slot", "SARC0015",
            "--with-profile", "--dry-run", "--data", "mine",
        ]);
        let SavesCommand::Import { from, pick, ours } = saves(import.unwrap()) else { panic!("not an import") };
        assert_eq!((from, ours.data), (PathBuf::from("other"), Some(PathBuf::from("mine"))));
        assert_eq!(ours.profile, None);
        assert_eq!(pick.slot, ["SARC0003", "SARC0015"]);
        assert!(pick.with_profile && pick.dry_run && !pick.all_story && !pick.force);

        let export = Cli::try_parse_from(["vodka", "saves", "export", "--to", "usb", "--all-story", "--force"]);
        let SavesCommand::Export { to, pick, ours } = saves(export.unwrap()) else { panic!("not an export") };
        assert_eq!((to, ours.data), (PathBuf::from("usb"), None));
        assert!(pick.all_story && pick.force && pick.slot.is_empty());

        let online = Cli::try_parse_from(["vodka", "saves", "list", "--profile", "online"]).unwrap();
        let SavesCommand::List { ours } = saves(online) else { panic!("not a list") };
        assert_eq!((ours.profile(), ours.data), (Some("online".to_owned()), None));
        let backup = Cli::try_parse_from(["vodka", "saves", "backup", "--to", "kept"]).unwrap();
        assert!(matches!(saves(backup), SavesCommand::Backup { to: Some(_), ours: Ours { data: None, .. } }));
        let list = Cli::try_parse_from(["vodka", "saves", "list", "--data", "there"]).unwrap();
        assert!(matches!(saves(list), SavesCommand::List { ours: Ours { data: Some(_), profile: None } }));

        for args in [
            &["vodka", "saves"][..],
            &["vodka", "saves", "import"],
            &["vodka", "saves", "export", "--all-story"],
            &["vodka", "saves", "list", "--slot", "SARC0003"],
            &["vodka", "saves", "backup", "--dry-run"],
        ] {
            assert!(Cli::try_parse_from(args).is_err(), "{args:?}");
        }
        for name in ["list", "backup", "import", "export"] {
            let help = Cli::try_parse_from(["vodka", "saves", name, "--help"]).err().expect("help");
            assert_eq!(help.kind(), ErrorKind::DisplayHelp, "{name}");
        }
    }

    /// The other port's tree is written here byte by byte, so this is the
    /// layout as documented meeting the runtime's reader, not its writer.
    #[test]
    fn saves_another_port_wrote_are_listed_and_imported() {
        let scratch = Scratch::new("import");
        let (theirs, ours) = (scratch.0.join("theirs"), scratch.0.join("ours"));
        let data = story(2, "Отъезд", 37.5);
        write_version(&theirs, "SARC0003", 6, &[("Save Game Data", &data), ("Save Game Header", &[1; 296])]);
        write_version(&theirs, "Player", 2, &[("profile", b"theirs")]);
        // A later write of theirs that was cut off: v6 is still their save.
        fs::create_dir(version_dir(&theirs, "SARC0003", 7)).unwrap();
        let from = transfer::locate(&theirs, None).unwrap();
        let to = transfer::destination(&ours, None);
        assert_eq!((&from, &to), (&theirs.join("7952987A/saves"), &ours.join("7952987A").join("saves")));

        let listed = list(&from).unwrap();
        let line = listed.iter().find(|l| l.contains("SARC0003")).unwrap();
        for part in ["v7 incomplete, live v6", "\"Отъезд\"", "2025-12-1", "37.5%", "ASAV v2"] {
            assert!(line.contains(part), "{part}: {line}");
        }
        assert!(line.contains(&format!("{} bytes", data.len() + 296)) && !line.contains("console"), "{line}");
        let player = listed.iter().find(|l| l.contains("Player")).unwrap();
        assert!(player.contains("v2  6 bytes") && !player.contains("ASAV"), "{player}");
        assert_eq!(listed.last().unwrap(), &format!("2 containers, {} bytes", data.len() + 296 + 6));

        let dry = Pick { dry_run: true, ..Pick::default() };
        let running = ["larp.exe (pid 7)".to_owned()];
        let planned = carry("import", &from, &to, &dry, &running).unwrap();
        assert!(planned[1].contains("SARC0003") && planned[1].contains("source v6 -> v1 (new)"), "{planned:?}");
        assert_eq!(planned.last().unwrap(), "dry run: nothing written");
        assert!(planned.iter().any(|l| l.contains("larp.exe (pid 7) is running")) && !ours.exists());

        let pick = Pick::default();
        let held = carry("import", &from, &to, &pick, &running).unwrap_err();
        assert!(format!("{held:#}").contains("larp.exe (pid 7) is running"), "{held:#}");
        assert!(!ours.exists());

        let done = carry("import", &from, &to, &pick, &[]).unwrap();
        assert!(done.iter().any(|l| l.starts_with("no backup")), "{done:?}");
        assert_eq!(done.last().unwrap(), "containers written and read back: 1");
        assert_eq!(fs::read(version_dir(&ours, "SARC0003", 1).join("0")).unwrap(), data);
        assert!(!version_dir(&ours, "Player", 1).exists(), "the profile stays out unless asked for");
        assert_eq!(list(&to).unwrap().len(), 4);

        // Again, with the profile: a version on top, the first one kept and backed up.
        let all = Pick { with_profile: true, ..Pick::default() };
        let again = carry("import", &from, &to, &all, &[]).unwrap();
        assert!(again.iter().any(|l| l.contains("source v6 -> v2 (live was v1, kept)")), "{again:?}");
        assert!(again.iter().any(|l| l.starts_with("backup of the destination: ")), "{again:?}");
        assert_eq!(fs::read(version_dir(&ours, "SARC0003", 1).join("0")).unwrap(), data);
        assert_eq!(fs::read(version_dir(&ours, "SARC0003", 2).join("0")).unwrap(), data);
        assert_eq!(fs::read(version_dir(&ours, "Player", 1).join("0")).unwrap(), b"theirs");
        let kept = backup_lines(&transfer::backup(&to, Some(&scratch.0.join("kept"))).unwrap());
        assert!(kept[0].starts_with("backup: ") && kept.last().unwrap().ends_with("copied and verified"), "{kept:?}");

        // A PS5 save is named as what it is, and nothing more is written.
        write_version(&theirs, "SARC0004", 1, &[("Save Game Data", &story(1, "PS5", 1.0))]);
        let console = list(&from).unwrap().into_iter().find(|l| l.contains("SARC0004")).unwrap();
        assert!(console.contains("ASAV v1 (console save)"), "{console}");
        let refused = carry("import", &from, &to, &pick, &[]).unwrap_err();
        let why = format!("{refused:#}");
        assert!(why.contains("SARC0004") && why.contains("console save") && why.contains("conversion"), "{why}");
        assert!(!version_dir(&ours, "SARC0003", 3).exists() && !version_dir(&ours, "SARC0004", 1).exists());
    }

    /// `--profile` is the runtime's `saves-<name>` beside the usual saves.
    #[test]
    fn a_profile_names_the_folder_the_runtime_would_use() {
        let scratch = Scratch::new("profile");
        let data = scratch.0.join("data");
        let ours = |profile: &str| Ours { data: Some(data.clone()), profile: Some(profile.to_owned()) };
        let title = data.join("7952987A");
        assert_eq!(ours("").profile(), None, "an empty name is the usual saves");
        assert_eq!(ours("").destination().unwrap(), title.join(larp_hle::runtime::saves_folder(None)));
        assert_eq!(ours("online").destination().unwrap(), title.join("saves-online"));
        assert_eq!(ours("online").destination().unwrap(), title.join(larp_hle::runtime::saves_folder(Some("online"))));
        assert_eq!(ours("No Such").destination().unwrap(), title.join("saves-other"));
        let missing = format!("{:#}", ours("online").source().unwrap_err());
        assert!(missing.contains("7952987A\\saves-online"), "{missing}");

        // Single player's save goes into the online profile and nowhere else.
        let data_blob = story(2, "Solo", 50.0);
        write_version(&data, "SARC0002", 1, &[("Save Game Data", &data_blob)]);
        let usual = ours("").source().unwrap();
        assert_eq!(usual, title.join("saves"));
        let to = ours("online").destination().unwrap();
        let done = carry("import", &usual, &to, &Pick::default(), &[]).unwrap();
        assert!(done.iter().any(|l| l.starts_with("note: online is a saves profile")), "{done:?}");
        assert_eq!(ours("online").source().unwrap(), to);
        let listed = list(&to).unwrap();
        assert!(listed[0].ends_with("saves-online") && listed[2].contains("SARC0002"), "{listed:?}");
        let copy = title.join("saves-online").join(PROVIDER);
        assert_eq!(fs::read_dir(copy).unwrap().count(), 1);
        assert_eq!(list(&usual).unwrap().len(), 4, "the usual saves are as they were");
        // A backup of the profile says which saves it holds.
        let kept = backup(&to, None).unwrap();
        let folder = PathBuf::from(kept[0].strip_prefix("backup: ").unwrap());
        assert_eq!(folder.parent().unwrap(), title.join("save-backups"));
        assert!(folder.join("7952987A").join("saves-online").is_dir() && !folder.join("7952987A/saves").exists());
    }
}
