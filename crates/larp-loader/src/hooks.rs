//! Per-build addresses in known title builds.
//!
//! Only per-build offsets live here (nothing of the title
//! itself). Every lookup checks the build's hash first.

/// First 16 hex digits of the BLAKE3 of the Series X 1.0.2.1 executable.
const BUILD_1_0_2_1: &str = "b99f876b74d4a77f";

/// The watchdog's heartbeat (title+0x71b6338): a time three of the title's
/// functions store there as it advances. The watchdog thread looks at it
/// once a second and ends the process when it has not changed for 30 looks
/// in a row, or when a section the title marked as GPU work has been open
/// for 300 s (the loop's first form only). The handler it calls decodes
/// "GPU Loc Sig" and writes 0x4d8bd421 to address 0: the kill the crash
/// reports show. Only the watchdog reads the heartbeat, and only to see
/// whether it changed, so a value written to it from outside counts as
/// the title advancing.
const HEARTBEAT: usize = 0x71b6338;

/// The address of the title's watchdog heartbeat ([`HEARTBEAT`]) in the
/// image at `base` whose original BLAKE3 is `hash`; `None` for another build.
pub fn watchdog_heartbeat(base: usize, hash: &blake3::Hash) -> Option<usize> {
    hash.to_hex().starts_with(BUILD_1_0_2_1).then_some(base + HEARTBEAT)
}

/// LinkoArts (0.48, VIctory-NVIDIA #1428): the watchdog's thread checks this flag before it
/// counts; the same loop kills the process at +0x23cf683 and at +0x2215c35.
/// The watchdog's quit flag (bit 0 of the byte at title+0x71b6340): set,
/// its thread leaves before it counts (found in VIctory-NVIDIA #1428).
const WATCHDOG_QUIT: usize = 0x71b6340;

/// Where the watchdog kills the process (title+0x23cf683):
/// `mov dword ptr [0], 0x4d8bd421`.
const WATCHDOG_TRAP: usize = 0x23cf683;
const WATCHDOG_TRAP_BYTES: [u8; 11] = [0xc7, 0x04, 0x25, 0x00, 0x00, 0x00, 0x00, 0x21, 0xd4, 0x8b, 0x4d];

/// The address of the title's watchdog quit flag ([`WATCHDOG_QUIT`]) in the
/// image at `base` whose original BLAKE3 is `hash`, when the watchdog's trap
/// is where it was found; `None` for another build.
pub fn watchdog_quit_flag(base: usize, hash: &blake3::Hash) -> Option<usize> {
    if !hash.to_hex().starts_with(BUILD_1_0_2_1) {
        return None;
    }
    // SAFETY: inside the mapped image of the build the offsets were read
    // from; code is readable.
    let found = unsafe {
        std::slice::from_raw_parts((base + WATCHDOG_TRAP) as *const u8, WATCHDOG_TRAP_BYTES.len())
    };
    (found == WATCHDOG_TRAP_BYTES).then_some(base + WATCHDOG_QUIT)
}

/// Whether `image` is the file name the loader gives the title's image of
/// build `build` (`larp-image-<build>.dll`, `crate::prepare`), in any case.
/// Takes no memory: the exception handler asks it of a faulting module.
fn image_of_build(image: &str, build: &str) -> bool {
    const PREFIX: &[u8] = b"larp-image-";
    const SUFFIX: &[u8] = b".dll";
    let image = image.as_bytes();
    let build = build.as_bytes();
    image.len() == PREFIX.len() + build.len() + SUFFIX.len()
        && image[..PREFIX.len()].eq_ignore_ascii_case(PREFIX)
        && image[PREFIX.len()..PREFIX.len() + build.len()].eq_ignore_ascii_case(build)
        && image[PREFIX.len() + build.len()..].eq_ignore_ascii_case(SUFFIX)
}

/// The title's script interpreter and the call it makes into a script for the
/// game, in 1.0.2.1, as far as ending such a call early needs them.
///
/// The interpreter is one function (title+0x3de2550, entered through a `jmp`
/// at +0x3de2540) with no frame pointer: past its prologue `rsp` stays its
/// frame to the `int3` padding at +0x3de9bab. It keeps the script thread it
/// runs at `[rsp+0x58]` and that thread's stack field (`thread+0x90`) at
/// `[rsp+0x70]`. A thread runs while the byte at `thread+0x10` is 1. Where a
/// script function has returned for good it sets that byte to 2 and leaves by
/// +0x3de7d66 (as it does when a native it called changed the byte); the
/// function at +0x3de1f10 that called it reads 2 as "the function returned",
/// takes the results and puts the thread's stack back. That function is the
/// script thread's method the wrapper at +0x51860 calls when the game calls a
/// script: the wrapper keeps the thread's byte, sets 1, and puts the kept
/// byte back after, so the thread runs on as it was.
pub(crate) struct ScriptVm {
    /// Where `rsp` is the interpreter's frame.
    pub body: std::ops::Range<usize>,
    pub thread_slot: usize,
    pub stack_slot: usize,
    pub stack_field: usize,
    pub state_field: usize,
    pub running: u8,
    pub returned: u8,
    /// Where the interpreter leaves after a function returned.
    pub exit: usize,
    /// `[rsp+return_slot]`: the interpreter's return address, `called_from`
    /// in the function the game calls a script with.
    pub return_slot: usize,
    pub called_from: usize,
    /// `[rsp+wrapper_slot]`: that function's return address, `wrapper_return`
    /// in the wrapper that puts the thread's byte back.
    pub wrapper_slot: usize,
    pub wrapper_return: usize,
    /// The title's code all this was read from: where, and its bytes.
    pub code: &'static [(usize, &'static [u8])],
}

const SCRIPT_VM: ScriptVm = ScriptVm {
    body: 0x3de256c..0x3de9bab,
    thread_slot: 0x58,
    stack_slot: 0x70,
    stack_field: 0x90,
    state_field: 0x10,
    running: 1,
    returned: 2,
    exit: 0x3de7d66,
    // Eight pushes and 0x4d8 below the return address.
    return_slot: 0x518,
    called_from: 0x3de2054,
    // The caller's seven pushes and 0x30, past its return address.
    wrapper_slot: 0x588,
    wrapper_return: 0x5188f,
    code: &[
        // cmp byte ptr [rcx+0x10], 1 (a thread runs while it is 1)
        (0x3de256c, &[0x80, 0x79, 0x10, 0x01]),
        // lea r13, [rbp+0x90]
        (0x3de25d0, &[0x4c, 0x8d, 0xad, 0x90, 0x00, 0x00, 0x00]),
        // mov [rsp+0x58], rbp; mov [rsp+0x70], r13
        (0x3de25e1, &[0x48, 0x89, 0x6c, 0x24, 0x58, 0x4c, 0x89, 0x6c, 0x24, 0x70]),
        // mov byte ptr [rbp+0x10], 2; vzeroupper; call (the exit)
        (0x3de7d62, &[0xc6, 0x45, 0x10, 0x02, 0xc5, 0xf8, 0x77, 0xe8]),
        // the padding after the interpreter's last instruction
        (0x3de9bab, &[0xcc]),
        // the caller: seven pushes and sub rsp, 0x30
        (0x3de1f10, &[0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xec, 0x30]),
        // ... call the interpreter, then cmp byte ptr [rsi+0x10], 2 a little after
        (0x3de204f, &[0xe8, 0xec, 0x04, 0x00, 0x00]),
        (0x3de206b, &[0x80, 0x7e, 0x10, 0x02]),
        // the wrapper: mov bl, [rsi+0x10]; mov byte ptr [rsi+0x10], 1; ...
        (0x51872, &[0x8a, 0x5e, 0x10, 0xc6, 0x46, 0x10, 0x01]),
        // ... call [r10+0x88]; mov [rsi+0x10], bl
        (0x51888, &[0x41, 0xff, 0x92, 0x88, 0x00, 0x00, 0x00, 0x88, 0x5e, 0x10]),
    ],
};

/// The script interpreter of the image named `image` ([`image_of_build`]);
/// `None` for another module or build.
pub(crate) fn script_vm(image: &str) -> Option<&'static ScriptVm> {
    image_of_build(image, BUILD_1_0_2_1).then_some(&SCRIPT_VM)
}

/// The title's test of one entity in a search of the entities near a place
/// (title+0x4aad3a0; the closest-vehicle native's loop calls it at
/// +0x4ab3863, three others at +0x4aad2f8, +0x4aad346 and +0x4aad833, and
/// each only tests `al` after). It looks up the entity's model
/// (`[entity+0x9c]`, +0x4eb3780) into r14 and reads `[r14+8]` at +0x4aad563.
/// A model the lookup does not know gives 0 there: a read of address 8. Its
/// own "no match" leaves by +0x4aad5e9 (`xor ebp, ebp; mov eax, ebp`, then
/// the epilogue), and rsp at +0x4aad563 is the one that epilogue expects:
/// after the prologue nothing between them pushes or pops.
pub(crate) struct ModelLookup {
    /// The read of the model's field.
    pub at: usize,
    /// The address that read faults on when the model is none.
    pub field: usize,
    /// The function's own "no match".
    pub no_match: usize,
    /// The title's code all this was read from: where, and its bytes.
    pub code: &'static [(usize, &'static [u8])],
}

const MODEL_LOOKUP: ModelLookup = ModelLookup {
    at: 0x4aad563,
    field: 0x8,
    no_match: 0x4aad5e9,
    code: &[
        // eight pushes and sub rsp, 0x78
        (0x4aad3a0, &[0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xec, 0x78]),
        // call (the model lookup); mov r15, rax; mov r14, rax
        (0x4aad519, &[0xe8, 0x62, 0x62, 0x40, 0x00, 0x49, 0x89, 0xc7, 0x49, 0x89, 0xc6]),
        // mov rcx, [r14+8]
        (0x4aad563, &[0x49, 0x8b, 0x4e, 0x08]),
        // xor ebp, ebp; mov eax, ebp; add rsp, 0x78; the eight pops; ret
        (
            0x4aad5e9,
            &[0x31, 0xed, 0x89, 0xe8, 0x48, 0x83, 0xc4, 0x78, 0x5b, 0x5d, 0x5f, 0x5e, 0x41, 0x5c, 0x41, 0x5d, 0x41, 0x5e, 0x41, 0x5f, 0xc3],
        ),
        // the closest-vehicle native's loop: call the test; test al, al; je
        (0x4ab3863, &[0xe8, 0x38, 0x9b, 0xff, 0xff, 0x84, 0xc0, 0x74, 0x15]),
    ],
};

/// The entity test of the image named `image`; `None` for another module or
/// build.
pub(crate) fn model_lookup(image: &str) -> Option<&'static ModelLookup> {
    image_of_build(image, BUILD_1_0_2_1).then_some(&MODEL_LOOKUP)
}

/// Whether `image` is the title's image of 1.0.2.1, as the loader names it.
pub(crate) fn is_title_1_0_2_1(image: &str) -> bool {
    image_of_build(image, BUILD_1_0_2_1)
}

#[cfg(test)]
mod tests {
    use super::*;

    /// The title's image of 1.0.2.1, as the loader names it.
    const IMAGE: &str = "larp-image-b99f876b74d4a77f.dll";

    #[test]
    fn an_image_is_told_by_the_loaders_name_for_its_build() {
        assert!(image_of_build(IMAGE, BUILD_1_0_2_1));
        assert!(image_of_build("LARP-IMAGE-B99F876B74D4A77F.DLL", BUILD_1_0_2_1));
        for other in [
            "larp-image-b99f876b74d4a77f",
            "larp-image-b99f876b74d4a77f.dll.bak",
            "xlarp-image-b99f876b74d4a77f.dll",
            "larp-image-b99f876b74d4a77e.dll",
            "larp-image-.dll",
            "vodka.exe",
            "",
        ] {
            assert!(!image_of_build(other, BUILD_1_0_2_1), "{other:?}");
        }
    }

    #[test]
    fn the_entity_tests_model_lookup_is_known_for_its_build_only() {
        let lookup = model_lookup(IMAGE).expect("1.0.2.1's entity test");
        assert!(std::ptr::eq(lookup, model_lookup("LARP-IMAGE-B99F876B74D4A77F.DLL").unwrap()));
        assert!(model_lookup("larp-image-0000000000000000.dll").is_none());
        assert!(model_lookup("CptnTrainer.dll").is_none());
        // The fault of the players' reports is its read, and the read and the
        // "no match" are in the function its prologue begins.
        assert_eq!(lookup.at, 0x4aad563);
        assert!((0x4aad3a0..lookup.at).contains(&0x4aad519) && lookup.at < lookup.no_match);
        assert!(lookup.code.iter().any(|&(rva, _)| rva == lookup.at));
        assert!(lookup.code.iter().any(|&(rva, _)| rva == lookup.no_match));
        // Every code check fits the 32 bytes the handler reads into.
        assert!(lookup.code.iter().all(|(_, bytes)| !bytes.is_empty() && bytes.len() <= 32));
    }

    #[test]
    fn the_script_interpreter_is_known_for_its_build_only() {
        let vm = script_vm(IMAGE).expect("1.0.2.1's interpreter");
        assert!(std::ptr::eq(vm, script_vm("LARP-IMAGE-B99F876B74D4A77F.DLL").unwrap()));
        assert!(script_vm("larp-image-0000000000000000.dll").is_none());
        assert!(script_vm("larp.exe").is_none());
        // The players' faults are in its body; its exit, the call's return
        // into +0x3de1f10, and the prologue another mod patches are not.
        for rva in [0x3de5030, 0x3de5cea, 0x3de5f4f] {
            assert!(vm.body.contains(&rva), "{rva:#x}");
        }
        assert!(!vm.body.contains(&0x3de2550) && !vm.body.contains(&0x3de2054));
        // Every code check fits the 16 bytes the handler reads into.
        assert!(vm.code.iter().all(|(_, bytes)| !bytes.is_empty() && bytes.len() <= 16));
    }
}
