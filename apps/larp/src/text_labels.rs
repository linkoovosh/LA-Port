//! LinkoArts 0.49.9: words of our own for text labels the title does not have, for the online
//! mod's map marks («Больница», «Отель», a server's place names).
//!
//! The mod names a mark with `_BLIP_SET_TEXT_BY_HASH` and a label hash of its own; the title then
//! looks the label up in its loaded text tables and finds nothing, and the mark's plate is empty.
//! Here the title's label lookup (`find_entry`: a table selector, the label, whether it is a hash,
//! one more argument; the label's 16-byte entry or null) is detoured: a hash the mod listed gets
//! an entry of ours, the rest go on to the title. An entry is a vtable and a pointer to the words;
//! everything that reads a label's words asks the entry's vtable (slot 1 of a plain entry copies
//! the pointer out), so an entry of ours carries the vtable of a plain entry of the title's, taken
//! from the first plain entry the title's own lookup returns, and our words.
//!
//! The list: `<mods>\Multi\text_labels.txt`, which the online mod writes whole (a `.tmp`, then a
//! rename): one `HHHHHHHH=words` per line (the hash in hex, eight digits; UTF-8 words, at most
//! 255 bytes). It is read again when it changes, looked at once a second by a thread of its own.
//! Words and entries are never freed: the title may keep a pointer to them.
//!
//! The addresses and the entry's layout for retail 1.0.2.1 were found from the facts VISE
//! (MIT, letilav0) publishes about this build; the mechanism here is our own. With the detour in
//! place `LARP_TEXT_LABELS=1` is set for the mods, which name marks only then.

use std::collections::HashMap;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicPtr, AtomicUsize, Ordering::Relaxed};
use std::time::{Duration, SystemTime};

const BUILD: &str = "b99f876b74d4a77f03af5f878223b27bd647b5c35a79d5decd9f716504239e93";
/// The title's label lookup.
const FIND_ENTRY: usize = 0x375_80D0;
/// Its first instructions: `push r15; push r14; push r13; push r12` (moved to the relay), then
/// `push rsi; push rdi; push rbp; push rbx; sub rsp, 0x78` (checked, left in place).
const FIND_ENTRY_MOVED: [u8; 8] = [0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54];
const FIND_ENTRY_AFTER: [u8; 8] = [0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x78];
/// A plain entry's words (its vtable's slot 1): `mov rax, [rcx+8]; vxorps xmm0, xmm0, xmm0 …`.
const GET_WORDS: usize = 0x375_6770;
const GET_WORDS_BYTES: [u8; 8] = [0x48, 0x8B, 0x41, 0x08, 0xC5, 0xF8, 0x57, 0xC0];
/// The longest words taken from the list, in bytes.
const MOST_WORDS: usize = 255;
/// How often the list is looked at.
const LOOK: Duration = Duration::from_secs(1);

/// A text table's entry for one label, as the title lays it out.
#[repr(C)]
struct Entry {
    vtable: usize,
    words: *const u8,
}

type Find = unsafe extern "system" fn(*mut u64, u32, u8, usize) -> *const Entry;

static ORIGINAL: AtomicUsize = AtomicUsize::new(0);
/// `GET_WORDS` in this run's image.
static GET_WORDS_AT: AtomicUsize = AtomicUsize::new(0);
/// The vtable of a plain entry of the title's, once one has been seen.
static PLAIN_VTABLE: AtomicUsize = AtomicUsize::new(0);
/// Our entries by label hash; null while there are none. Each table is kept for good.
static OURS: AtomicPtr<HashMap<u32, &'static Entry>> = AtomicPtr::new(std::ptr::null_mut());

/// Detours the title's label lookup on retail 1.0.2.1 and starts the list's reader. Call before
/// the title runs.
pub fn install(hash: &str, base: usize) {
    if std::env::var("LARP_TEXT_LABELS").is_ok_and(|v| matches!(v.trim(), "0" | "off")) {
        tracing::info!("text labels: off (LARP_TEXT_LABELS=0); the mods do not name map marks");
        return;
    }
    if !BUILD.eq_ignore_ascii_case(hash) {
        tracing::debug!("text labels: none for this build");
        return;
    }
    // SAFETY: this exact image is mapped and no title thread runs yet; both reads are inside it.
    let (after, words) = unsafe {
        (
            std::slice::from_raw_parts((base + FIND_ENTRY + FIND_ENTRY_MOVED.len()) as *const u8, 8),
            std::slice::from_raw_parts((base + GET_WORDS) as *const u8, 8),
        )
    };
    if after != FIND_ENTRY_AFTER || words != GET_WORDS_BYTES {
        tracing::warn!("text labels: the title's lookup is not as expected; map marks keep the title's words");
        return;
    }
    GET_WORDS_AT.store(base + GET_WORDS, Relaxed);
    // SAFETY: the moved bytes are whole instructions without relative operands, checked by the
    // detour; `find_entry` has the lookup's signature and lives as long as the process.
    let placed = unsafe {
        larp_loader::detour(base + FIND_ENTRY, &FIND_ENTRY_MOVED, &[], find_entry as *const () as usize, &ORIGINAL)
    };
    if let Err(error) = placed {
        tracing::warn!(%error, "text labels: the title's lookup not detoured; map marks keep the title's words");
        return;
    }
    // SAFETY: set before the title and the mods' threads run; read by the mods later.
    unsafe { std::env::set_var("LARP_TEXT_LABELS", "1") };
    let started = std::thread::Builder::new().name("larp-text-labels".into()).spawn(read_list);
    match started {
        Ok(_) => tracing::info!(
            "text labels: the title's lookup at title+{FIND_ENTRY:#x} detoured; words for the online mod's \
             map marks from Multi\\text_labels.txt (LARP_TEXT_LABELS=1)"
        ),
        Err(error) => tracing::warn!(%error, "text labels: the list's reader did not start"),
    }
}

/// The detour: an entry of ours for a hash the list has, else the title's own lookup.
unsafe extern "system" fn find_entry(selector: *mut u64, label: u32, is_hash: u8, more: usize) -> *const Entry {
    if is_hash != 0 && let Some(entry) = ours(label) {
        return entry;
    }
    // SAFETY: published before the detour went in; the title's own arguments.
    let found = unsafe { std::mem::transmute::<usize, Find>(ORIGINAL.load(Relaxed))(selector, label, is_hash, more) };
    if PLAIN_VTABLE.load(Relaxed) == 0 && !found.is_null() {
        // SAFETY: an entry the title returned; its vtable has a second slot.
        let vtable = unsafe { (*found).vtable };
        if vtable != 0 && unsafe { (vtable as *const usize).add(1).read() } == GET_WORDS_AT.load(Relaxed) {
            PLAIN_VTABLE.store(vtable, Relaxed);
        }
    }
    found
}

fn ours(label: u32) -> Option<*const Entry> {
    let table = OURS.load(Relaxed);
    if table.is_null() {
        return None;
    }
    // SAFETY: tables are leaked, never freed.
    unsafe { &*table }.get(&label).map(|e| std::ptr::from_ref::<Entry>(e))
}

/// The list's reader: looks at the file once a second and makes a new table when it changed or
/// when a plain entry's vtable was first seen.
fn read_list() {
    let mut seen: Option<(PathBuf, SystemTime)> = None;
    let mut words: Vec<(u32, &'static [u8])> = Vec::new();
    let mut built_with = 0;
    loop {
        if let Some(path) = list_path(&crate::mods::mod_dirs()) {
            let changed = std::fs::metadata(&path).and_then(|m| m.modified()).ok();
            if let Some(at) = changed
                && seen.as_ref().is_none_or(|(p, t)| p != &path || *t != at)
                && let Ok(text) = std::fs::read(&path)
            {
                words = parse(&String::from_utf8_lossy(&text)).into_iter().map(|(h, w)| (h, keep(&w))).collect();
                tracing::info!(labels = words.len(), path = %path.display(), "text labels: the online mod's list read");
                seen = Some((path, at));
                built_with = 0;
            }
        }
        let vtable = PLAIN_VTABLE.load(Relaxed);
        if vtable != 0 && built_with != vtable {
            let table: HashMap<u32, &'static Entry> = words
                .iter()
                .map(|&(hash, w)| (hash, &*Box::leak(Box::new(Entry { vtable, words: w.as_ptr() }))))
                .collect();
            OURS.store(Box::into_raw(Box::new(table)), Relaxed);
            built_with = vtable;
        }
        std::thread::sleep(LOOK);
    }
}

/// The words as the title reads them: NUL-terminated, kept for good.
fn keep(words: &str) -> &'static [u8] {
    let mut bytes = words.as_bytes().to_vec();
    bytes.push(0);
    Box::leak(bytes.into_boxed_slice())
}

/// `<mods>\Multi\text_labels.txt` in the first folder of mods that has it.
fn list_path(dirs: &[PathBuf]) -> Option<PathBuf> {
    dirs.iter().map(|d| d.join("Multi").join("text_labels.txt")).find(|p| Path::is_file(p))
}

/// The list's lines: `HHHHHHHH=words`, the hash in hex (eight digits), the words UTF-8 without
/// NUL, at most [`MOST_WORDS`] bytes, cut at a character's end. Other lines are passed over.
fn parse(text: &str) -> Vec<(u32, String)> {
    text.lines()
        .filter_map(|line| {
            let line = line.trim_start_matches('\u{feff}');
            let (hash, words) = line.split_once('=')?;
            if hash.len() != 8 {
                return None;
            }
            let hash = u32::from_str_radix(hash, 16).ok()?;
            let words = words.trim_end_matches('\r');
            if words.is_empty() || words.contains('\0') {
                return None;
            }
            let mut end = words.len().min(MOST_WORDS);
            while !words.is_char_boundary(end) {
                end -= 1;
            }
            Some((hash, words[..end].to_owned()))
        })
        .collect()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_list_s_lines_give_hash_and_words() {
        let text = "\u{feff}0A1B2C3D=Больница\r\nDEADBEEF=Отель\nshort=no\n0000000G=bad\n12345678=\n9ABCDEF0=Курьерская служба";
        assert_eq!(
            parse(text),
            [
                (0x0A1B_2C3D, "Больница".to_owned()),
                (0xDEAD_BEEF, "Отель".to_owned()),
                (0x9ABC_DEF0, "Курьерская служба".to_owned())
            ]
        );
        let long = format!("11111111={}", "ж".repeat(200));
        let (_, words) = &parse(&long)[0];
        assert!(words.len() <= MOST_WORDS && words.chars().all(|c| c == 'ж'));
    }

    #[test]
    fn kept_words_end_with_a_nul() {
        assert_eq!(keep("Отель").last(), Some(&0));
        assert_eq!(&keep("ab")[..], b"ab\0");
    }

    #[test]
    fn the_list_is_found_in_the_first_folder_that_has_it() {
        let root = std::env::temp_dir().join(format!("larp-text-labels-{}", std::process::id()));
        let (a, b) = (root.join("a"), root.join("b"));
        std::fs::create_dir_all(b.join("Multi")).unwrap();
        std::fs::create_dir_all(&a).unwrap();
        std::fs::write(b.join("Multi").join("text_labels.txt"), "0A1B2C3D=x").unwrap();
        assert_eq!(list_path(&[a.clone(), b.clone()]), Some(b.join("Multi").join("text_labels.txt")));
        assert_eq!(list_path(&[a]), None);
        let _ = std::fs::remove_dir_all(root);
    }

    #[test]
    fn a_listed_hash_gets_our_entry_and_others_none() {
        let words = keep("Больница");
        let entry: &'static Entry = Box::leak(Box::new(Entry { vtable: 0x1000, words: words.as_ptr() }));
        let table: HashMap<u32, &'static Entry> = [(0x0A1B_2C3D, entry)].into_iter().collect();
        OURS.store(Box::into_raw(Box::new(table)), Relaxed);
        let got = ours(0x0A1B_2C3D).expect("listed");
        // SAFETY: the entry made above.
        assert_eq!(unsafe { (*got).words }, words.as_ptr());
        assert!(ours(0x1234_5678).is_none());
    }
}
