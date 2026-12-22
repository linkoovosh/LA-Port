//! LinkoArts: the role-play set over the game's files. What a listed block
//! decodes to is changed on its way into the title's memory; the files on
//! disk are never written and nothing of the game's is in the set.
//!
//! `LARP_RP_FILES` names the set (the launcher gives it for a start on a
//! role-play server, from its signed role-play pack). It counts only with
//! the saves profile of such a start (`LARP_SAVES_PROFILE=rp`), so neither
//! single-player nor a start on another server (`online`) ever has it,
//! whatever is left in the environment.
//! The title reads its texts and icons before a server is chosen, so the
//! set holds for the whole run.
//!
//! A set is text, one entry a line, `#` a comment:
//!
//! ```text
//! linkoarts-rp-files 1
//! archive data.rpf 481544304                  the archive's name and size
//! block <offset> <stored> <decoded> <blake3 of the decoded block> <name>
//! at <position in the decoded block> <bytes in hex>
//! ```
//!
//! An edit replaces bytes at its position and never changes a length. A
//! block whose decoded bytes have another sum (another version of the game,
//! or a file changed by a mod) is left as it is, and the log says so. A
//! block of another language is another offset, so it is simply not met. A
//! set with any line that does not read is refused whole.
//!
//! The change is made after the caches took their copy ([`apply`] is called
//! once the destination is filled): the RAM cache and the store on disk hold
//! the game's own bytes only, with the set and without it.

use std::collections::HashMap;
use std::path::Path;
use std::sync::OnceLock;
use std::sync::atomic::{AtomicU8, Ordering::Relaxed};

use super::{BCPACK, Request, ZLIB, store::FileId};

/// The variable naming the set's file.
pub const VAR: &str = "LARP_RP_FILES";
/// The saves profile of a start on a role-play server.
const PROFILE: &str = "rp";
const HEADER: &str = "linkoarts-rp-files 1";
/// A set is a few hundred kilobytes; anything far larger is no set.
const MOST_BYTES: u64 = 64 << 20;

const WAITING: u8 = 0;
const APPLIED: u8 = 1;
const REFUSED: u8 = 2;

pub(super) struct Block {
    name: String,
    stored: u32,
    decoded: u32,
    sum: [u8; 32],
    edits: Vec<(usize, Vec<u8>)>,
    state: AtomicU8,
}

/// One archive's listed blocks, by their offset in it.
pub(super) struct Archive {
    name: String,
    size: u64,
    blocks: HashMap<u64, Block>,
}

struct Set {
    archives: Vec<Archive>,
}

/// What of the set has happened so far in this run.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Status {
    /// Blocks the set lists.
    pub blocks: usize,
    /// Of them changed at least once.
    pub applied: usize,
    /// Of them met with other contents, and left as they are.
    pub refused: usize,
}

/// The set of this start; `None` when there is none (not a role-play start,
/// or its file did not read).
pub fn status() -> Option<Status> {
    let set = set()?;
    let states = || set.archives.iter().flat_map(|a| a.blocks.values()).map(|b| b.state.load(Relaxed));
    Some(Status {
        blocks: states().count(),
        applied: states().filter(|&s| s == APPLIED).count(),
        refused: states().filter(|&s| s == REFUSED).count(),
    })
}

fn set() -> Option<&'static Set> {
    static SET: OnceLock<Option<Set>> = OnceLock::new();
    SET.get_or_init(|| {
        let path = std::env::var_os(VAR).filter(|v| !v.is_empty())?;
        if !counts(crate::runtime::saves_profile().as_deref()) {
            println!("rp files       {VAR} is set, but this is no role-play start: not used, the game's files as they are");
            return None;
        }
        match load(Path::new(&path)) {
            Ok(set) => {
                let blocks: usize = set.archives.iter().map(|a| a.blocks.len()).sum();
                println!(
                    "rp files       ON for this whole run: {blocks} blocks of {} archives (the files on disk stay as they are)",
                    set.archives.len()
                );
                Some(set)
            }
            Err(why) => {
                println!("rp files       the set did not read ({why}): not used, the game's files as they are");
                None
            }
        }
    })
    .as_ref()
}

/// Whether a start with this saves profile has the set.
fn counts(profile: Option<&str>) -> bool {
    profile == Some(PROFILE)
}

fn load(path: &Path) -> Result<Set, String> {
    let size = std::fs::metadata(path).map_err(|e| e.to_string())?.len();
    if size > MOST_BYTES {
        return Err(format!("{size} bytes, more than a set has"));
    }
    parse(&std::fs::read_to_string(path).map_err(|e| e.to_string())?)
}

fn parse(text: &str) -> Result<Set, String> {
    let mut lines = text
        .trim_start_matches('\u{feff}')
        .lines()
        .enumerate()
        .map(|(n, l)| (n + 1, l.trim()))
        .filter(|(_, l)| !l.is_empty() && !l.starts_with('#'));
    if lines.next().map(|(_, l)| l) != Some(HEADER) {
        return Err(format!("the first line is not «{HEADER}»"));
    }
    let mut set = Set { archives: Vec::new() };
    let mut last: Option<u64> = None;
    for (n, line) in lines {
        let bad = |what: &str| format!("line {n}: {what}");
        let mut words = line.split_whitespace();
        let kind = words.next().unwrap_or_default();
        let mut word = || words.next().ok_or_else(|| bad("too short"));
        match kind {
            "archive" => {
                let name = word()?.to_ascii_lowercase();
                let size = word()?.parse().map_err(|_| bad("the archive's size"))?;
                if set.archives.iter().any(|a| a.name == name) {
                    return Err(bad("an archive given twice"));
                }
                set.archives.push(Archive { name, size, blocks: HashMap::new() });
                last = None;
            }
            "block" => {
                let offset = word()?.parse().map_err(|_| bad("the block's offset"))?;
                let stored = word()?.parse().map_err(|_| bad("the block's stored size"))?;
                let decoded = word()?.parse().map_err(|_| bad("the block's decoded size"))?;
                let sum = unhex(word()?).and_then(|b| b.try_into().ok()).ok_or_else(|| bad("the block's sum"))?;
                let name = word()?.to_owned();
                let archive = set.archives.last_mut().ok_or_else(|| bad("a block before any archive"))?;
                let block = Block { name, stored, decoded, sum, edits: Vec::new(), state: AtomicU8::new(WAITING) };
                if archive.blocks.insert(offset, block).is_some() {
                    return Err(bad("a block given twice"));
                }
                last = Some(offset);
            }
            "at" => {
                let at: usize = word()?.parse().map_err(|_| bad("the position"))?;
                let bytes = unhex(word()?).filter(|b| !b.is_empty()).ok_or_else(|| bad("the bytes"))?;
                let block = last
                    .and_then(|offset| set.archives.last_mut()?.blocks.get_mut(&offset))
                    .ok_or_else(|| bad("an edit before any block"))?;
                if at.checked_add(bytes.len()).is_none_or(|end| end > block.decoded as usize) {
                    return Err(bad("an edit past the block's end"));
                }
                block.edits.push((at, bytes));
            }
            _ => return Err(bad("an unknown entry")),
        }
        if words.next().is_some() {
            return Err(bad("too long"));
        }
    }
    Ok(set)
}

fn unhex(text: &str) -> Option<Vec<u8>> {
    if !text.len().is_multiple_of(2) || !text.bytes().all(|b| b.is_ascii_hexdigit()) {
        return None;
    }
    (0..text.len()).step_by(2).map(|i| u8::from_str_radix(&text[i..i + 2], 16).ok()).collect()
}

/// The blocks the set lists of the archive just opened; `None` for every
/// file of a run without a set, which is all its later reads look at.
pub(super) fn of_file(id: Option<&FileId>) -> Option<&'static Archive> {
    let set = set()?;
    let id = id?;
    let archive = archive_of(set, id.basename()?, id.size())?;
    if archive.size == id.size() {
        return Some(archive);
    }
    None
}

fn archive_of<'a>(set: &'a Set, name: &str, size: u64) -> Option<&'a Archive> {
    let archive = set.archives.iter().find(|a| a.name == name)?;
    if archive.size != size {
        for block in archive.blocks.values() {
            block.state.store(REFUSED, Relaxed);
        }
        println!(
            "rp files       {name} has {size} bytes, the set is for {}: another version of the game, left as it is",
            archive.size
        );
    }
    Some(archive)
}

/// Changes `out`, the decoded bytes of `request` as they lie in their
/// destination, where the set says so. Called with every cache served.
pub(super) fn apply(archive: &Archive, request: &Request, out: &mut [u8]) {
    let Some(block) = archive.blocks.get(&request.offset) else { return };
    if request.options & (ZLIB | BCPACK) == 0 {
        return;
    }
    let same = request.source_size == block.stored
        && out.len() == block.decoded as usize
        && blake3::hash(out) == blake3::Hash::from_bytes(block.sum);
    let state = if same { APPLIED } else { REFUSED };
    if same {
        for (at, bytes) in &block.edits {
            out[*at..*at + bytes.len()].copy_from_slice(bytes);
        }
    }
    if block.state.swap(state, Relaxed) != state {
        println!(
            "rp files       {}/{}: {}",
            archive.name,
            block.name,
            if same { "changed" } else { "other contents than the set is for, left as it is" }
        );
    }
}

#[cfg(test)]
pub(super) mod tests {
    use super::*;

    /// A set with one block of `archive`, kept for the whole test run.
    pub(in crate::modules::dstorage) fn one_block(offset: u64, stored: u32, original: &[u8], edits: &[(usize, &[u8])]) -> &'static Archive {
        let hex = |b: &[u8]| b.iter().map(|b| format!("{b:02x}")).collect::<String>();
        let mut text = format!(
            "{HEADER}\narchive test.rpf 1\nblock {offset} {stored} {} {} a/block\n",
            original.len(),
            blake3::hash(original).to_hex()
        );
        for (at, bytes) in edits {
            text += &format!("at {at} {}\n", hex(bytes));
        }
        let mut set = parse(&text).unwrap_or_else(|e| panic!("{e}"));
        Box::leak(Box::new(set.archives.remove(0)))
    }

    type Listed = ((u64, u32, u32), &'static [(usize, Vec<u8>)]);

    /// A built set's archives with their blocks (offset, stored and decoded size) and edits.
    pub(in crate::modules::dstorage) fn all(path: &Path) -> Vec<(&'static Archive, Vec<Listed>)> {
        let set: &'static Set = Box::leak(Box::new(load(path).unwrap_or_else(|e| panic!("{e}"))));
        let listed = |a: &'static Archive| a.blocks.iter().map(|(&at, b)| ((at, b.stored, b.decoded), &b.edits[..]));
        set.archives.iter().map(|a| (a, listed(a).collect())).collect()
    }

    pub(in crate::modules::dstorage) fn name(archive: &Archive) -> &str {
        &archive.name
    }

    pub(in crate::modules::dstorage) fn state(archive: &Archive) -> (bool, bool) {
        let s = archive.blocks.values().next().unwrap().state.load(Relaxed);
        (s == APPLIED, s == REFUSED)
    }

    #[test]
    fn a_set_reads_and_any_bad_line_refuses_it_whole() {
        let sum = blake3::hash(b"12345678").to_hex();
        let good = format!(
            "\u{feff}# ours\r\n{HEADER}\r\n\r\narchive Data.rpf 100\r\nblock 16 5 8 {sum} data/lang\r\nat 2 4142\r\nat 7 00\r\n"
        );
        let set = parse(&good).unwrap_or_else(|e| panic!("{e}"));
        let archive = &set.archives[0];
        assert_eq!((archive.name.as_str(), archive.size), ("data.rpf", 100));
        assert_eq!(archive.blocks[&16].edits, [(2, b"AB".to_vec()), (7, vec![0])]);

        for (from, to) in [
            (HEADER, "linkoarts-rp-files 2"),
            ("at 7 00", "at 7 0000"),
            ("at 7 00", "at 18446744073709551615 0000"),
            ("at 7 00", "at 7 0"),
            ("at 7 00", "at 7"),
            ("at 7 00", "at 7 00 1"),
            ("at 7 00", "zero 7 00"),
            ("at 7 00", "at 7 é0"),
            ("archive Data.rpf 100", "archive Data.rpf"),
            ("archive Data.rpf 100", "# none"),
            (&sum.as_str()[..4], "zz"),
        ] {
            assert!(parse(&good.replacen(from, to, 1)).is_err(), "{from} -> {to}");
        }
        let twice = format!("{good}block 16 5 8 {sum} again\n");
        assert!(parse(&twice).is_err());
        assert!(parse("").is_err());
    }

    #[test]
    fn only_a_role_play_start_has_the_set() {
        assert!(counts(Some("rp")));
        for profile in [None, Some("online"), Some("RP"), Some("rp2"), Some("")] {
            assert!(!counts(profile), "{profile:?}");
        }
    }

    #[test]
    fn an_archive_of_another_size_is_another_version_and_is_left_alone() {
        let sum = blake3::hash(b"12345678").to_hex();
        let set = parse(&format!("{HEADER}\narchive data.rpf 100\nblock 16 5 8 {sum} x\nat 0 00\n"))
            .unwrap_or_else(|e| panic!("{e}"));
        assert!(archive_of(&set, "levels.rpf", 100).is_none());
        assert_eq!(archive_of(&set, "data.rpf", 100).unwrap().blocks[&16].state.load(Relaxed), WAITING);
        assert_eq!(archive_of(&set, "data.rpf", 101).unwrap().blocks[&16].state.load(Relaxed), REFUSED);
    }
}
