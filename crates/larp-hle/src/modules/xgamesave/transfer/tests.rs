use std::collections::BTreeMap;

use super::super::legacy_tests::Fixture;
use super::super::{Provider, current, read};
use super::*;

const SCID: &str = "00000000-0000-0000-0000-00007952987a";
const HEADER_BLOB: &str = "Save Game Header";

fn provider(saves: &Path) -> PathBuf {
    saves.join(format!("{:016X}", xuser::XUID)).join(SCID)
}

/// A story save's data blob: the open header, then `body` for the sealed part.
fn story(version: u32, title: &str, time: u64, percent: f32, slot: &str, body: &[u8]) -> Vec<u8> {
    let mut blob = vec![0_u8; HEADER_SIZE];
    blob[..4].copy_from_slice(b"ASAV");
    blob[0x04..0x08].copy_from_slice(&version.to_le_bytes());
    blob[0x10..0x14].copy_from_slice(&0x0001_0002_u32.to_le_bytes());
    blob[0x14..0x18].copy_from_slice(&(HEADER_SIZE as u32).to_le_bytes());
    blob[0x20..0x28].copy_from_slice(&time.to_le_bytes());
    for (i, unit) in title.encode_utf16().enumerate() {
        blob[0x28 + 2 * i..][..2].copy_from_slice(&unit.to_le_bytes());
    }
    blob[0x128..][..slot.len()].copy_from_slice(slot.as_bytes());
    blob[0x158..0x15c].copy_from_slice(&percent.to_le_bytes());
    blob.extend_from_slice(body);
    blob
}

/// Commits a version as the runtime does; earlier versions stay.
fn put(saves: &Path, name: &str, number: u64, display: &str, blobs: &[(&str, &[u8])]) -> PathBuf {
    let dir = container_dir(&provider(saves), name);
    let sources: Vec<_> = blobs.iter().map(|(n, data)| (*n, Source::Data(data))).collect();
    commit(&dir, number, name, display, &sources).unwrap();
    dir
}

/// A story save with its two blobs; returns the data blob.
fn put_story(saves: &Path, name: &str, number: u64, body: &[u8]) -> Vec<u8> {
    let data = story(2, &format!("Mission of {name}"), 1_766_000_000, 12.5, name, body);
    put(saves, name, number, "", &[(DATA_BLOB, &data), (HEADER_BLOB, &[7; 296])]);
    data
}

/// Every folder (`None`) and file (its bytes) under `dir`, by relative path.
fn snapshot(dir: &Path) -> BTreeMap<PathBuf, Option<Vec<u8>>> {
    fn walk(root: &Path, dir: &Path, out: &mut BTreeMap<PathBuf, Option<Vec<u8>>>) {
        for entry in fs::read_dir(dir).unwrap() {
            let path = entry.unwrap().path();
            let key = path.strip_prefix(root).unwrap().to_owned();
            if path.is_dir() {
                out.insert(key, None);
                walk(root, &path, out);
            } else {
                out.insert(key, Some(fs::read(&path).unwrap()));
            }
        }
    }
    let mut out = BTreeMap::new();
    if dir.is_dir() {
        walk(dir, dir, &mut out);
    }
    out
}

/// The blobs as the title gets them: the runtime's provider and read path.
fn runtime_read(saves: &Path, name: &str) -> Vec<(String, Vec<u8>)> {
    let provider = Provider::open(saves, Some(SCID)).unwrap();
    assert_eq!(provider.root, self::provider(saves));
    read(&provider.container(name), None).unwrap()
}

fn request<'a>(from: &'a Path, to: &'a Path, selection: &'a Selection) -> Request<'a> {
    Request { from, to, selection, dry_run: false, force: false, running: &[] }
}

fn plan<'a>(from: &'a Path, to: &'a Path, selection: &'a Selection) -> Request<'a> {
    Request { dry_run: true, ..request(from, to, selection) }
}

fn refusal<T: std::fmt::Debug>(result: Result<T, Error>) -> String {
    match result {
        Err(Error::Refused(why)) => why,
        other => panic!("not refused: {other:?}"),
    }
}

fn names(steps: &[Step]) -> Vec<&str> {
    steps.iter().map(|s| s.name.as_str()).collect()
}

#[test]
fn the_open_header_gives_title_time_and_completion() {
    let title = "Глава 3: «Ω» 😀";
    let blob = story(2, title, 1_766_000_000, 45.5, "SARC0003", b"sealed");
    let header = Header::parse(&blob).unwrap();
    assert_eq!(header.title, title);
    assert_eq!(header.time, 1_766_000_000);
    assert_eq!(header.percent, 45.5);
    assert_eq!(header.slot, "SARC0003");
    assert_eq!((header.version, header.flags, header.header_size), (2, 0x0001_0002, 0x170));
    assert!(header.is_pc());
    // The header alone is enough, and a time past 32 bits is kept.
    let late = story(2, "", 0x1_0000_0001, 0.0, "", b"");
    assert_eq!(late.len(), HEADER_SIZE);
    assert_eq!(Header::parse(&late).unwrap().time, 0x1_0000_0001);
    // A title that fills its field has no NUL to end it.
    let full = "я".repeat(128);
    assert_eq!(Header::parse(&story(2, &full, 0, 0.0, "", b"")).unwrap().title, full);

    // PS5 writes version 1; another header size is not a PC save either.
    let console = Header::parse(&story(1, title, 0, 0.0, "SARC0003", b"sealed")).unwrap();
    assert_eq!(console.version, 1);
    assert!(!console.is_pc());
    let mut odd = blob.clone();
    odd[0x14..0x18].copy_from_slice(&0x180_u32.to_le_bytes());
    assert!(!Header::parse(&odd).unwrap().is_pc());

    let mut other = blob.clone();
    other[..4].copy_from_slice(b"VASA");
    assert_eq!(Header::parse(&other), Err(HeaderError::BadMagic));
    assert_eq!(Header::parse(b"NOPE"), Err(HeaderError::BadMagic));
    assert_eq!(Header::parse(&blob[..HEADER_SIZE - 1]), Err(HeaderError::TooShort));
    assert_eq!(Header::parse(b"ASA"), Err(HeaderError::TooShort));
    assert_eq!(Header::parse(b""), Err(HeaderError::TooShort));
}

#[test]
fn dates_follow_the_calendar() {
    assert_eq!(civil(0), [1970, 1, 1, 0, 0, 0]);
    assert_eq!(civil(-1), [1969, 12, 31, 23, 59, 59]);
    assert_eq!(civil(951_782_400), [2000, 2, 29, 0, 0, 0]);
    assert_eq!(civil(951_868_799), [2000, 2, 29, 23, 59, 59]);
    assert_eq!(civil(951_868_800), [2000, 3, 1, 0, 0, 0]);
    assert_eq!(civil(1_709_251_200), [2024, 3, 1, 0, 0, 0]);
    assert_eq!(civil(1_767_225_599), [2025, 12, 31, 23, 59, 59]);
    assert_eq!(civil(4_102_444_800), [2100, 1, 1, 0, 0, 0]);

    // Local time is within a day of UTC, whatever the zone.
    let shown = local(1_766_000_000).unwrap();
    assert!(shown[0] == 2025 && shown[1] == 12 && (16..=18).contains(&shown[2]), "{shown:?}");
    assert_eq!(local_time(1_766_000_000).unwrap().len(), "2025-12-17 19:33:20".len());
    assert_eq!(local_time(u64::MAX), None);
    let stamp = stamp(1_766_000_000);
    assert!(stamp.starts_with("2025-12-1") && stamp.len() == 19, "{stamp}");
    assert!(stamp.bytes().all(|b| b.is_ascii_digit() || b == b'-' || b == b'_'), "{stamp}");
}

#[test]
fn a_scan_shows_what_the_runtime_would_load_and_changes_nothing() {
    let fixture = Fixture::new();
    let saves = saves_in(&fixture.0, None);
    let first = put_story(&saves, "SARC0001", 1, b"one");
    // A newer version with a torn manifest: the older one is live.
    let second = put(&saves, "SARC0002", 1, "", &[(DATA_BLOB, b"old")]);
    fs::create_dir(second.join("v2")).unwrap();
    fs::write(second.join("v2").join(MANIFEST), b"torn").unwrap();
    // The only version names a blob that is not there.
    let third = container_dir(&provider(&saves), "SARC0003");
    fs::create_dir_all(third.join("v1")).unwrap();
    fs::write(third.join("v1").join(MANIFEST), layout::manifest("SARC0003", "", &["gone"])).unwrap();
    put(&saves, "Player", 3, "", &[("profile", b"my profile")]);
    // What the runtime clears on sight and never shows.
    let staged = container_dir(&provider(&saves), "SARC0004").join("v2.new");
    fs::create_dir_all(&staged).unwrap();
    let gone = container_dir(&provider(&saves), "SARC0005").with_extension("gone");
    fs::create_dir(&gone).unwrap();
    // The old layout, which the runtime converts when the title starts.
    let old = provider(&saves).join("SARC0009");
    fs::create_dir(&old).unwrap();
    fs::write(old.join("save"), b"legacy").unwrap();
    fs::create_dir(provider(&saves).join("notes")).unwrap();

    let before = snapshot(&fixture.0);
    let found = scan(&saves).unwrap();
    assert_eq!(snapshot(&fixture.0), before, "a scan only reads");
    assert!(staged.is_dir() && gone.is_dir() && second.join("v2").is_dir());

    let listed: Vec<_> = found.entries.iter().map(|e| e.name.as_str()).collect();
    assert_eq!(listed, ["Player", "SARC0001", "SARC0002", "SARC0003"]);
    assert_eq!(found.legacy, [old]);
    let [player, one, two, three] = &found.entries[..] else { unreachable!() };
    assert!(!player.story() && one.story());
    assert_eq!((player.user.as_str(), player.config.as_str()), ("0009000000000001", SCID));
    let live = one.live().unwrap();
    assert_eq!((live.number, live.bytes()), (1, first.len() as u64 + 296));
    assert_eq!(live.blobs[0], Blob { name: DATA_BLOB.into(), size: first.len() as u64 });
    let header = live.header().unwrap().unwrap();
    assert_eq!((header.title.as_str(), header.percent, header.version), ("Mission of SARC0001", 12.5, 2));
    assert_eq!(player.live().unwrap().header().unwrap(), Err(HeaderError::BadMagic));

    assert_eq!((two.live().unwrap().number, two.highest, &two.incomplete[..]), (1, 2, &[2][..]));
    assert!(matches!(three.state, State::Incomplete));
    assert_eq!((three.highest, &three.incomplete[..], three.dir.as_path()), (1, &[1][..], third.as_path()));

    assert_eq!(locate(&fixture.0, None), Some(saves.clone()));
    assert_eq!(locate(&fixture.0.join("7952987A"), None), Some(saves.clone()));
    assert_eq!(locate(&saves, None), Some(saves.clone()));
    assert_eq!(locate(&provider(&saves), None), None);
    assert_eq!(locate(&fixture.0.join("nowhere"), None), None);
    assert_eq!(destination(&fixture.0, None), saves);
    let fresh = fixture.0.join("usb");
    assert_eq!(destination(&fresh, None), fresh.join("7952987A").join("saves"));
    assert!(scan(&destination(&fresh, None)).unwrap().is_empty() && !fresh.exists());
}

#[test]
fn a_backup_is_a_verified_copy_and_is_never_overwritten() {
    let fixture = Fixture::new();
    let saves = saves_in(&fixture.0, None);
    let story = put_story(&saves, "SARC0001", 2, b"story");
    put(&saves, "Player", 1, "Profile", &[("profile", b"me")]);
    let torn = container_dir(&provider(&saves), "SARC0003");
    fs::create_dir_all(torn.join("v1")).unwrap();
    fs::write(torn.join("v1").join(MANIFEST), b"torn").unwrap();
    fs::write(torn.join("v1").join("0"), b"what is left").unwrap();
    let old = provider(&saves).join("SARC0009");
    fs::create_dir(&old).unwrap();
    fs::write(old.join("save"), b"legacy").unwrap();
    let before = snapshot(&saves);

    let done = backup(&saves, None).unwrap();
    assert_eq!(done.folder.parent().unwrap(), fixture.0.join("7952987A").join(BACKUPS));
    assert_eq!(done.folder.file_name().unwrap().len(), "2026-12-19_10-00-00".len());
    assert!(!partial(&done.folder).exists() && done.left.is_empty());
    // The backup is a data folder: the same tree, file for file.
    let copy = locate(&done.folder, None).unwrap();
    assert_eq!(copy, saves_in(&done.folder, None));
    assert_eq!(snapshot(&copy), before);
    assert_eq!(done.files(), 4 + 3 + 2 + 1);
    let live: Vec<_> = done.copied.iter().map(|c| (c.name.as_str(), c.version, c.files)).collect();
    assert_eq!(live, [("Player", Some(1), 3), ("SARC0001", Some(2), 4), ("SARC0003", None, 2), ("SARC0009", None, 1)]);
    // Both blobs, the count and the manifest.
    let manifest = layout::manifest("SARC0001", "", &[DATA_BLOB, HEADER_BLOB]).len() as u64;
    assert_eq!(done.copied[1].bytes, story.len() as u64 + 296 + 4 + manifest);
    assert_eq!(fs::read(copy_of(&copy, "SARC0001", 2).join("0")).unwrap(), story);

    // Its folder is taken now: not written to again, by name or by clock.
    let kept = snapshot(&done.folder);
    assert!(refusal(backup_into(&saves, &done.folder)).contains("never overwritten"));
    let unfinished = fixture.0.join("unfinished");
    fs::create_dir(partial(&unfinished)).unwrap();
    assert!(refusal(backup_into(&saves, &unfinished)).contains("never overwritten"));
    let again = backup(&saves, None).unwrap();
    assert_ne!(again.folder, done.folder);
    assert_eq!(again.folder.parent(), done.folder.parent());
    assert_eq!(snapshot(&done.folder), kept);
    assert_eq!(snapshot(&again.folder), kept);

    let elsewhere = backup(&saves, Some(&fixture.0.join("kept"))).unwrap();
    assert_eq!(elsewhere.folder.parent().unwrap(), fixture.0.join("kept"));
    assert_eq!(snapshot(&elsewhere.folder), kept);

    assert!(refusal(backup(&saves, Some(&saves.join("inside")))).contains("inside the saves folder"));
    let repo = Path::new(env!("CARGO_MANIFEST_DIR")).join("save-backups-test");
    assert!(refusal(backup(&saves, Some(&repo))).contains("source tree"));
    assert!(!repo.exists());
    let empty = saves_in(&fixture.0.join("empty"), None);
    assert!(refusal(backup(&empty, None)).contains("no saves"));
    assert!(!fixture.0.join("empty").exists());
    assert_eq!(snapshot(&saves), before, "a backup only reads the saves");
}

fn copy_of(saves: &Path, name: &str, version: u64) -> PathBuf {
    container_dir(&provider(saves), name).join(format!("v{version}"))
}

#[test]
fn a_copy_that_differs_is_no_copy() {
    let fixture = Fixture::new();
    let from = fixture.0.join("from");
    fs::write(&from, b"payload").unwrap();
    assert_eq!(copy_verified(&from, &fixture.0.join("a"), Some(7)).unwrap(), 7);
    assert_eq!(fs::read(fixture.0.join("a")).unwrap(), b"payload");
    // The size seen when the version was checked no longer holds.
    assert!(matches!(copy_verified(&from, &fixture.0.join("b"), Some(6)), Err(Error::Mismatch(_))));
    assert!(!fixture.0.join("b").exists());
    // An existing file is never written over.
    fs::write(fixture.0.join("c"), b"mine").unwrap();
    assert!(matches!(copy_verified(&from, &fixture.0.join("c"), None), Err(Error::Io { .. })));
    assert_eq!(fs::read(fixture.0.join("c")).unwrap(), b"mine");
    assert!(refusal(copy_verified(&fixture.0, &fixture.0.join("d"), None)).contains("not a plain file"));
    assert_ne!(fnv(b"payload"), fnv(b"paYload"));
    assert_eq!(fnv(b""), 0xcbf2_9ce4_8422_2325);
    assert_eq!(fnv(b"a"), 0xaf63_dc4c_8601_ec8c);
}

#[test]
fn an_import_adds_a_version_the_runtime_loads_and_keeps_the_old_ones() {
    let fixture = Fixture::new();
    let ours = saves_in(&fixture.0.join("ours"), None);
    let theirs = saves_in(&fixture.0.join("theirs"), None);
    put_story(&ours, "SARC0003", 3, b"older");
    let was = put_story(&ours, "SARC0003", 4, b"ours");
    put(&ours, "Player", 1, "", &[("profile", b"our profile")]);
    // A leftover of an interrupted update keeps its number out of use.
    let slot = container_dir(&provider(&ours), "SARC0003");
    fs::create_dir(slot.join("v6.new")).unwrap();
    let theirs_data = story(2, "Theirs", 1_766_000_000, 80.0, "SARC0003", b"their progress");
    let theirs_header = [9_u8; 296];
    // Not in the runtime's order of blobs: the import puts them in it.
    put(&theirs, "SARC0003", 9, "Slot 3", &[(HEADER_BLOB, &theirs_header), (DATA_BLOB, &theirs_data)]);
    let other = put_story(&theirs, "SARC0001", 1, b"first");
    put(&theirs, "Player", 2, "", &[("profile", b"their profile")]);
    let before = snapshot(&ours);
    let source = snapshot(&theirs);

    let selection = Selection::default();
    let done = transfer(&request(&theirs, &ours, &selection)).unwrap();
    assert!(done.written && done.skipped.is_empty());
    assert_eq!(names(&done.steps), ["SARC0001", "SARC0003"]);
    let [new, next] = &done.steps[..] else { unreachable!() };
    assert_eq!((new.source, new.version, new.replaces, new.blobs), (1, 1, None, 2));
    assert_eq!((next.source, next.version, next.replaces, next.blobs), (9, 7, Some(4), 2));
    assert_eq!((next.bytes, next.dir.as_path()), (theirs_data.len() as u64 + 296, slot.as_path()));

    // Nothing that was there has changed or gone, the leftover included.
    let after = snapshot(&ours);
    for (path, data) in &before {
        assert_eq!(after.get(path), Some(data), "{}", path.display());
    }
    assert_eq!(snapshot(&theirs), source);
    // The new version is laid out as the runtime writes one.
    let written = slot.join("v7");
    assert_eq!(fs::read(written.join("0")).unwrap(), theirs_data);
    assert_eq!(fs::read(written.join("1")).unwrap(), theirs_header);
    assert_eq!(fs::read(written.join(BLOB_COUNT)).unwrap(), 2_u32.to_le_bytes());
    let manifest = layout::manifest("SARC0003", "Slot 3", &[DATA_BLOB, HEADER_BLOB]);
    assert_eq!(fs::read(written.join(MANIFEST)).unwrap(), manifest);
    assert_eq!(fs::read_dir(&written).unwrap().count(), 4);
    assert!(!slot.join("v7.new").exists());
    // What was live is in the backup, beside the saves.
    let kept = done.backup.as_ref().unwrap();
    assert_eq!(kept.folder.parent().unwrap(), ours.parent().unwrap().join(BACKUPS));
    assert_eq!(fs::read(copy_of(&saves_in(&kept.folder, None), "SARC0003", 4).join("0")).unwrap(), was);
    assert_eq!(snapshot(&copy_of(&saves_in(&kept.folder, None), "Player", 1)), snapshot(&copy_of(&ours, "Player", 1)));

    // The runtime's own provider and read path: the import is the save now.
    let read = runtime_read(&ours, "SARC0003");
    assert_eq!(read, [(DATA_BLOB.to_owned(), theirs_data), (HEADER_BLOB.to_owned(), theirs_header.to_vec())]);
    let live = current(&slot).unwrap().unwrap();
    assert_eq!((live.dir, live.display.as_str()), (written, "Slot 3"));
    assert_eq!(runtime_read(&ours, "SARC0001")[0], (DATA_BLOB.to_owned(), other));
    assert_eq!(runtime_read(&ours, "Player"), [("profile".to_owned(), b"our profile".to_vec())]);
}

#[test]
fn a_console_save_is_refused_before_anything_is_written() {
    let fixture = Fixture::new();
    let ours = saves_in(&fixture.0.join("ours"), None);
    let theirs = saves_in(&fixture.0.join("theirs"), None);
    put_story(&ours, "SARC0001", 1, b"ours");
    put_story(&theirs, "SARC0001", 5, b"fine");
    let ps5 = story(1, "PS5", 1_766_000_000, 3.0, "SARC0002", b"sealed");
    put(&theirs, "SARC0002", 1, "", &[(DATA_BLOB, &ps5), (HEADER_BLOB, &[0; 296])]);
    let mut sized = story(2, "Other", 1_766_000_000, 3.0, "SARC0004", b"sealed");
    sized[0x14..0x18].copy_from_slice(&0x100_u32.to_le_bytes());
    put(&theirs, "SARC0004", 1, "", &[(DATA_BLOB, &sized)]);
    put(&theirs, "SARC0006", 1, "", &[(DATA_BLOB, b"not a save at all")]);
    let before = snapshot(&fixture.0);

    let all = Selection { all_story: true, ..Selection::default() };
    for attempt in [request(&theirs, &ours, &all), plan(&theirs, &ours, &all)] {
        let why = refusal(transfer(&attempt));
        assert!(why.contains("SARC0002: ASAV version 1, header size 0x170: a console save"), "{why}");
        assert!(why.contains("SARC0004: ASAV version 2, header size 0x100: a console save"), "{why}");
        assert!(why.contains("needs conversion first"), "{why}");
        assert!(why.contains("SARC0006: no ASAV header"), "{why}");
        assert!(!why.contains("SARC0001"), "{why}");
        assert_eq!(snapshot(&fixture.0), before);
    }
    let one = Selection { slots: vec!["SARC0002".into()], ..Selection::default() };
    assert!(refusal(transfer(&request(&theirs, &ours, &one))).contains("console save"));
    assert_eq!(snapshot(&fixture.0), before);

    // The PC save beside them can still be named and moved.
    let fine = Selection { slots: vec!["SARC0001".into(), "SARC0001".into()], ..Selection::default() };
    let done = transfer(&request(&theirs, &ours, &fine)).unwrap();
    assert_eq!(names(&done.steps), ["SARC0001"]);
    assert_eq!(runtime_read(&ours, "SARC0001")[0].1, story(2, "Mission of SARC0001", 1_766_000_000, 12.5, "SARC0001", b"fine"));
}

#[test]
fn a_dry_run_plans_and_writes_nothing_and_a_running_game_stops_a_real_one() {
    let fixture = Fixture::new();
    let ours = saves_in(&fixture.0.join("ours"), None);
    let theirs = saves_in(&fixture.0.join("theirs"), None);
    put_story(&ours, "SARC0015", 2, b"ours");
    put_story(&theirs, "SARC0015", 1, b"theirs");
    put_story(&theirs, "SARC0000", 1, b"new");
    let before = snapshot(&fixture.0);
    let running = ["vodka.exe (pid 4242)".to_owned()];
    let selection = Selection::default();

    // A plan may be made while the game runs: it touches nothing.
    let planned = Request { running: &running, ..plan(&theirs, &ours, &selection) };
    let done = transfer(&planned).unwrap();
    assert!(!done.written && done.backup.is_none());
    assert_eq!(names(&done.steps), ["SARC0000", "SARC0015"]);
    assert_eq!((done.steps[1].version, done.steps[1].replaces), (3, Some(2)));
    assert_eq!(snapshot(&fixture.0), before);
    // Nor into a destination that is not there yet.
    let fresh = destination(&fixture.0.join("fresh"), None);
    assert_eq!(transfer(&plan(&theirs, &fresh, &selection)).unwrap().steps[1].version, 1);
    assert_eq!(snapshot(&fixture.0), before);

    let held = Request { running: &running, ..request(&theirs, &ours, &selection) };
    let why = refusal(transfer(&held));
    assert!(why.contains("vodka.exe (pid 4242) is running") && why.contains("--force"), "{why}");
    assert_eq!(snapshot(&fixture.0), before);
    let forced = Request { force: true, ..held };
    assert!(transfer(&forced).unwrap().written);
    assert_eq!(runtime_read(&ours, "SARC0015")[0].1, runtime_read(&theirs, "SARC0015")[0].1);

    // Not counted: this process, though the tool itself is `vodka.exe`.
    let own = format!("(pid {})", std::process::id());
    assert!(!game_processes().iter().any(|p| p.ends_with(&own)));
}

#[test]
fn an_export_and_an_import_round_trip_byte_for_byte() {
    let fixture = Fixture::new();
    let ours = saves_in(&fixture.0.join("ours"), None);
    // Names the folder encodes: `/` and `.` never reach a file name.
    let settings = "Profile/Settings.v2";
    let long = format!("SettingsProfileSettings_{}", "x".repeat(120));
    let auto = put_story(&ours, "SARC0015", 7, &[0xa5; 5000]);
    put(&ours, "Player", 4, "Player", &[("profile", b"\x00\xff binary \r\n")]);
    put(&ours, settings, 2, "", &[("a.bin", b"A"), ("b/c", b""), ("z", &[1; 300])]);
    put(&ours, &long, 1, "", &[("only", b"long")]);
    let everything = Selection { with_profile: true, ..Selection::default() };

    let usb = fixture.0.join("usb");
    let out = destination(&usb, None);
    assert_eq!(out, usb.join("7952987A").join("saves"));
    let exported = transfer(&request(&ours, &out, &everything)).unwrap();
    assert_eq!(names(&exported.steps), ["Player", settings, "SARC0015", long.as_str()]);
    assert!(exported.steps.iter().all(|s| s.version == 1 && s.replaces.is_none()));
    // An empty destination has nothing to back up.
    assert!(exported.backup.is_none() && !out.with_file_name(BACKUPS).exists());
    let folder = container_dir(&provider(&out), settings);
    let file = folder.file_name().unwrap().to_str().unwrap();
    assert!(file.starts_with("Profile%2FSettings%2Ev2~") && folder.join("v1").is_dir(), "{file}");
    assert_eq!(container_dir(&provider(&out), &long).file_name().unwrap().len(), 100 + 1 + 16);
    // The common layout, as any port reads it.
    assert_eq!(fs::read(copy_of(&out, "SARC0015", 1).join("0")).unwrap(), auto);
    assert_eq!(fs::read(copy_of(&out, "SARC0015", 1).join("1")).unwrap(), [7; 296]);

    let theirs = saves_in(&fixture.0.join("theirs"), None);
    let imported = transfer(&request(&locate(&usb, None).unwrap(), &theirs, &everything)).unwrap();
    assert_eq!(names(&imported.steps), names(&exported.steps));
    for name in ["SARC0015", "Player", settings, long.as_str()] {
        let original = runtime_read(&ours, name);
        assert!(!original.is_empty(), "{name}");
        assert_eq!(runtime_read(&theirs, name), original, "{name}");
        assert_eq!(runtime_read(&out, name), original, "{name}");
    }
    let found = scan(&theirs).unwrap();
    assert_eq!(found.entries[0].live().unwrap().display, "Player");
    assert_eq!(found.entries.iter().filter(|e| e.story()).count(), 1);

    // A second export adds a version there and keeps the first one in a backup.
    let again = transfer(&request(&ours, &out, &Selection::default())).unwrap();
    assert_eq!((names(&again.steps), again.steps[0].version, again.steps[0].replaces), (vec!["SARC0015"], 2, Some(1)));
    assert_eq!(again.backup.unwrap().folder.parent().unwrap(), out.with_file_name(BACKUPS));
    assert!(copy_of(&out, "SARC0015", 1).join("0").is_file());
}

#[test]
fn the_selection_keeps_the_profile_out_unless_asked() {
    let fixture = Fixture::new();
    let from = saves_in(&fixture.0.join("from"), None);
    let to = saves_in(&fixture.0.join("to"), None);
    put_story(&from, "SARC0001", 1, b"one");
    put_story(&from, "SARC0002", 1, b"two");
    put(&from, "Player", 1, "", &[("profile", b"me")]);
    let torn = container_dir(&provider(&from), "SARC0007");
    fs::create_dir_all(torn.join("v1")).unwrap();
    fs::write(torn.join("v1").join(MANIFEST), b"torn").unwrap();
    let only_profile = saves_in(&fixture.0.join("profile"), None);
    put(&only_profile, "Player", 1, "", &[("profile", b"me")]);
    let before = snapshot(&fixture.0);
    let pick = |slots: &[&str], all_story, with_profile| Selection {
        slots: slots.iter().map(|s| (*s).to_owned()).collect(),
        all_story,
        with_profile,
    };
    let planned = |selection: &Selection| transfer(&plan(&from, &to, selection));

    let default = planned(&pick(&[], false, false)).unwrap();
    assert_eq!(names(&default.steps), ["SARC0001", "SARC0002"]);
    assert_eq!(default.skipped, ["SARC0007: no complete version"]);
    assert_eq!(names(&planned(&pick(&[], true, false)).unwrap().steps), ["SARC0001", "SARC0002"]);
    assert_eq!(names(&planned(&pick(&["SARC0002"], false, false)).unwrap().steps), ["SARC0002"]);
    assert_eq!(names(&planned(&pick(&["SARC0002"], true, false)).unwrap().steps), ["SARC0002", "SARC0001"]);
    assert_eq!(names(&planned(&pick(&["SARC0002"], false, true)).unwrap().steps), ["SARC0002", "Player"]);
    assert_eq!(names(&planned(&pick(&[], false, true)).unwrap().steps), ["Player", "SARC0001", "SARC0002"]);
    assert_eq!(names(&planned(&pick(&["Player"], false, true)).unwrap().steps), ["Player"]);

    assert!(refusal(planned(&pick(&["Player"], false, false))).contains("--with-profile"));
    assert!(refusal(planned(&pick(&["SARC0042"], false, false))).contains("SARC0042: no such container"));
    assert!(refusal(planned(&pick(&["sarc0001"], false, false))).contains("no such container"));
    assert!(refusal(planned(&pick(&["SARC0007"], false, false))).contains("SARC0007: no complete version"));
    let selection = Selection::default();
    assert!(refusal(transfer(&plan(&from, &from, &selection))).contains("source and destination overlap"));
    let nested = destination(&from.join("inside"), None);
    assert!(refusal(transfer(&request(&from, &nested, &selection))).contains("overlap"));
    assert!(refusal(transfer(&request(&nested, &from, &selection))).contains("no saves folder"));
    assert!(refusal(transfer(&plan(&to, &from, &selection))).contains("no saves folder"));
    assert!(refusal(transfer(&plan(&only_profile, &to, &selection))).contains("nothing to move"));
    assert_eq!(snapshot(&fixture.0), before);

    // Game-derived data never goes into a source tree.
    let repo = Path::new(env!("CARGO_MANIFEST_DIR")).join("saves-test");
    assert!(refusal(transfer(&request(&from, &saves_in(&repo, None), &selection))).contains("source tree"));
    assert!(!repo.exists());
    // Past the title's quota it could not save any more.
    let full = container_dir(&provider(&to), "Player").join("v1");
    fs::create_dir_all(&full).unwrap();
    fs::write(full.join(MANIFEST), layout::manifest("Player", "", &["big"])).unwrap();
    let big = fs::File::create(full.join("0")).unwrap();
    big.set_len(QUOTA).unwrap();
    drop(big);
    assert!(refusal(transfer(&request(&from, &to, &selection))).contains("quota"));
    assert!(!to.with_file_name(BACKUPS).exists() && !container_dir(&provider(&to), "SARC0001").exists());
    let mut rest = snapshot(&fixture.0);
    rest.retain(|path, _| !path.starts_with("to"));
    assert_eq!(rest, before);
}

/// A saves profile (`LARP_SAVES_PROFILE`, online play) is `saves-<name>`
/// beside the usual saves, named by the runtime's own `saves_folder`.
#[test]
fn a_saves_profile_is_a_folder_of_its_own_beside_the_usual_saves() {
    let fixture = Fixture::new();
    let data = &fixture.0;
    let usual = saves_in(data, None);
    let online = saves_in(data, Some("online"));
    assert_eq!(usual, data.join("7952987A").join(runtime::saves_folder(None)));
    assert_eq!(online, data.join("7952987A").join("saves-online"));
    assert_eq!(online, usual.with_file_name(runtime::saves_folder(Some("online"))));
    // A name the runtime does not take is its `saves-other`, never the usual saves.
    assert_eq!(saves_in(data, Some("../saves")), usual.with_file_name("saves-other"));
    assert_eq!((profile_of(&usual), profile_of(&online)), (None, Some("online")));
    assert_eq!(profile_of(&usual.with_file_name("saves-Online")), None);
    assert_eq!(profile_of(&usual.with_file_name("save-backups")), None);

    let single = put_story(&usual, "SARC0001", 1, b"single player");
    assert_eq!(locate(data, None), Some(usual.clone()));
    assert_eq!(locate(data, Some("online")), None, "no profile yet");
    assert_eq!(destination(data, Some("online")), online);
    let server = put_story(&online, "SARC0015", 3, b"online");
    fs::write(online.join("base-version.txt"), "7\n").unwrap();
    assert_eq!(locate(data, Some("online")), Some(online.clone()));
    assert_eq!(locate(&data.join("7952987A"), Some("online")), Some(online.clone()));
    // A saves folder named itself is taken as it is, whatever profile is asked for.
    assert_eq!(locate(&online, None), Some(online.clone()));
    assert_eq!(locate(&usual, Some("online")), Some(usual.clone()));
    let listed = |saves: &Path| -> Vec<String> {
        scan(saves).unwrap().entries.into_iter().map(|e| e.name).collect()
    };
    assert_eq!((listed(&usual), listed(&online)), (vec!["SARC0001".to_owned()], vec!["SARC0015".to_owned()]));

    // A backup keeps the profile's name and the version of its base.
    let kept = backup(&online, None).unwrap();
    assert_eq!(kept.folder.parent().unwrap(), data.join("7952987A").join(BACKUPS));
    assert_eq!(locate(&kept.folder, None), None);
    let copy = locate(&kept.folder, Some("online")).unwrap();
    assert_eq!(copy, saves_in(&kept.folder, Some("online")));
    assert_eq!(snapshot(&copy), snapshot(&online));
    assert_eq!(kept.copied.last().unwrap().files, 1);
    assert_eq!(fs::read(copy.join("base-version.txt")).unwrap(), b"7\n");

    // Moving into the profile leaves the usual saves alone, and the other way round.
    let before = snapshot(&usual);
    let selection = Selection::default();
    let done = transfer(&request(&usual, &online, &selection)).unwrap();
    assert_eq!((names(&done.steps), done.steps[0].version), (vec!["SARC0001"], 1));
    assert_eq!(done.backup.unwrap().folder.parent(), kept.folder.parent());
    assert_eq!(snapshot(&usual), before);
    assert_eq!(fs::read(online.join("base-version.txt")).unwrap(), b"7\n");
    assert_eq!(runtime_read(&online, "SARC0001")[0].1, single);
    assert_eq!(runtime_read(&online, "SARC0015")[0].1, server);
    let slot = Selection { slots: vec!["SARC0015".into()], ..Selection::default() };
    transfer(&request(&online, &usual, &slot)).unwrap();
    assert_eq!(runtime_read(&usual, "SARC0015")[0].1, server);
    assert_eq!(listed(&usual), ["SARC0001", "SARC0015"]);
}
