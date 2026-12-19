use std::mem::transmute;
use std::ptr::null;
use std::sync::atomic::{AtomicU64, Ordering};
use std::thread::sleep;
use std::time::{Duration, Instant};

use windows::Win32::Graphics::Direct3D12::{
    D3D12_COMMAND_LIST_TYPE_COMPUTE, D3D12_COMMAND_LIST_TYPE_DIRECT, D3D12_COMMAND_QUEUE_DESC,
    D3D12_COMPARISON_FUNC_EQUAL,
};

use super::{
    ALLOCATOR_IIDS, LIST_FUNCTIONS, LIST_IIDS, List, NEWER_LIST_FUNCTIONS, Object, PAGEABLE_IIDS,
    S_OK, This, Written, close, create_allocator, defer_write, new_list,
};
use crate::host::wait_test_support::{QueueGate, adapter_name, queue_state};
use crate::host::{Host, host, late};
use crate::queue::{
    QUEUE_TEST, Releaser, release_held, release_held_at_present, release_held_at_present_with,
};
use crate::queues::{COMPUTE, GRAPHICS, for_kind};

const DIRECT: u32 = D3D12_COMMAND_LIST_TYPE_DIRECT.0 as u32;
const COMPUTE_KIND: u32 = D3D12_COMMAND_LIST_TYPE_COMPUTE.0 as u32;
const EQUAL: u32 = D3D12_COMPARISON_FUNC_EQUAL.0 as u32;
const TIMEOUT: Duration = Duration::from_secs(5);

struct GuestObject(This);

impl GuestObject {
    fn slot(&self, index: usize) -> *const () {
        // All object pointers are live, and the test names slots in the
        // applicable guest interface table.
        unsafe { *(*self.0).table().add(index) }
    }
}

impl Drop for GuestObject {
    fn drop(&mut self) {
        let release: extern "system" fn(This) -> u32 = unsafe { transmute(self.slot(2)) };
        release(self.0);
    }
}

fn queue(kind: u32) -> GuestObject {
    let desc = D3D12_COMMAND_QUEUE_DESC {
        Type: if kind == COMPUTE_KIND {
            D3D12_COMMAND_LIST_TYPE_COMPUTE
        } else {
            D3D12_COMMAND_LIST_TYPE_DIRECT
        },
        ..Default::default()
    };
    let mut result = null();
    assert_eq!(
        crate::queue::create(
            null(),
            (&raw const desc).cast(),
            &PAGEABLE_IIDS[0],
            &mut result,
        ),
        S_OK
    );
    GuestObject(result)
}

fn fence() -> GuestObject {
    let mut result = null();
    assert_eq!(
        crate::fence::create(null(), 0, 0, &crate::fence::FENCE_IIDS[0], &mut result),
        S_OK
    );
    GuestObject(result)
}

fn completed(fence: &GuestObject) -> u64 {
    crate::fence::value(fence.0)
}

type QueueFenceCall = extern "system" fn(This, This, u64) -> crate::object::HRESULT;

/// The queue's Signal: slot 14 of the older table, 16 of the newer.
fn queue_signal(queue: &GuestObject, fence: &GuestObject, value: u64) {
    let slot = if crate::device::newer() { 16 } else { 14 };
    // SAFETY: a live queue of ours; the slot is its Signal, of this signature.
    let signal: QueueFenceCall = unsafe { transmute(queue.slot(slot)) };
    assert_eq!(signal(queue.0, fence.0, value), S_OK);
}

/// The queue's Wait: the slot after its Signal.
fn queue_wait(queue: &GuestObject, fence: &GuestObject, value: u64) {
    let slot = if crate::device::newer() { 17 } else { 15 };
    // SAFETY: a live queue of ours; the slot is its Wait, of this signature.
    let wait: QueueFenceCall = unsafe { transmute(queue.slot(slot)) };
    assert_eq!(wait(queue.0, fence.0, value), S_OK);
}

fn fence_signal(fence: &GuestObject, value: u64) {
    assert_eq!(crate::fence::signal(fence.0, value), S_OK);
}

/// What a present on `queue` does to the queues under
/// `LARP_PRESENT_OWN_QUEUE=1` (`crate::queue`'s present calls just this
/// then). The rest of a present (the frame's counts, the picture) is not
/// part of what these tests look at, and is left out so that they do not
/// depend on the switch of the process they run in.
fn present_x(queue: &GuestObject) {
    release_held_at_present(queue.0, late());
}

/// LinkoArts (larp #6286): no number of presents on one queue passes
/// another queue's wait for a fence; its producer's signal does.
#[test]
fn present_x_keeps_other_fence_waits() {
    let _guard = QUEUE_TEST.lock().unwrap_or_else(|e| e.into_inner());
    let observed = [(COMPUTE_KIND, "different kinds"), (DIRECT, "same kind")].map(|(consumer_kind, case)| {
        let producer = fence();
        let done = fence();
        let progress = fence();
        let presenting = queue(DIRECT);
        let consumer = queue(consumer_kind);
        let independent = queue(DIRECT);
        assert_eq!((completed(&producer), completed(&done)), (0, 0));

        queue_wait(&consumer, &producer, 1);
        queue_signal(&consumer, &done, 7);
        present_x(&presenting);
        let first = completed(&done);

        queue_signal(&independent, &progress, 3);
        let between = (completed(&progress), completed(&done));
        present_x(&presenting);
        let second = completed(&done);

        // A count of presents says nothing of another queue's producer.
        for _ in 0..256 {
            present_x(&presenting);
        }
        let after_many_presents = completed(&done);

        fence_signal(&producer, 1);
        pump();
        let after_producer = completed(&done);
        println!(
            "{case}: done {first} after the first present, {between:?} (progress, done) between presents, done {second} after the second present, {after_many_presents} after 256 more presents, done {after_producer} after Signal(F, 1)"
        );
        (first, between, second, after_many_presents, after_producer)
    });
    assert_eq!(observed, [(0, (3, 0), 0, 0, 7); 2]);
}

/// The presenting queue passes its own unmet wait at its present; a queue
/// that waited for what the presenter then signals runs on in the same
/// pass; a third queue at the same unmet fence stays until it is signalled.
#[test]
fn present_x_overrides_only_its_own_wait() {
    let _guard = QUEUE_TEST.lock().unwrap_or_else(|e| e.into_inner());
    let producer = fence();
    let presenting_done = fence();
    let consumer_done = fence();
    let progress = fence();
    let presenting = queue(DIRECT);
    let consumer = queue(COMPUTE_KIND);
    let following = queue(DIRECT);

    // Looked at before the presenter lets its signal go: it runs on once
    // the pass comes back to its wait, met by then.
    queue_wait(&following, &presenting_done, 5);
    queue_signal(&following, &progress, 3);
    queue_wait(&presenting, &producer, 1);
    queue_wait(&consumer, &producer, 1);
    queue_signal(&presenting, &presenting_done, 5);
    queue_signal(&consumer, &consumer_done, 7);
    assert_eq!((completed(&presenting_done), completed(&consumer_done)), (0, 0));

    present_x(&presenting);
    let after_present = (completed(&presenting_done), completed(&consumer_done));
    let progress_at_present = completed(&progress);
    assert_eq!(completed(&producer), 0);
    fence_signal(&producer, 1);
    let after_producer = (completed(&presenting_done), completed(&consumer_done));
    println!(
        "(presenting, consumer): {after_present:?} after the present with progress {progress_at_present}, {after_producer:?} after Signal(F, 1)"
    );
    assert_eq!(after_present, (5, 0));
    assert_eq!(progress_at_present, 3);
    assert_eq!(after_producer, (5, 7));
}

/// With submissions sent ahead, the pass that forces nothing comes first,
/// under the same hold of the lock: a producer that is ready runs before
/// the presenting queue is let past its wait for it.
#[test]
fn present_x_late_pass_runs_ready_producer_first() {
    let _guard = QUEUE_TEST.lock().unwrap_or_else(|e| e.into_inner());
    let gate = fence();
    let ready = fence();
    let consumer = queue(DIRECT);
    let producer = queue(COMPUTE_KIND);

    // The consumer is looked at first. Its signal is the last word only if
    // the producer was let go before the consumer was forced.
    queue_wait(&consumer, &ready, 1);
    queue_signal(&consumer, &ready, 2);
    queue_wait(&producer, &gate, 1);
    queue_signal(&producer, &ready, 1);
    assert_eq!(completed(&ready), 0);

    release_held_at_present_with(consumer.0, true, || crate::fence::set(gate.0, 1));

    // Both signals are made at once unless a hardware test left flights to
    // settle: then their signals come behind those.
    if completed(&ready) < 2 {
        crate::host::settle_for_fence();
    }
    let observed = completed(&ready);
    println!("late=true: guest fence {observed}");
    assert_eq!(observed, 2);
}

#[test]
fn fence_wait_releases_the_following_signal_without_a_present() {
    let _guard = QUEUE_TEST.lock().unwrap_or_else(|e| e.into_inner());
    let consumer = queue(DIRECT);
    let gate = fence();
    let completed = fence();
    let slot = if crate::device::newer() { 16 } else { 14 };
    type FenceCall = extern "system" fn(This, This, u64) -> crate::object::HRESULT;
    let signal: FenceCall = unsafe { transmute(consumer.slot(slot)) };
    let wait: FenceCall = unsafe { transmute(consumer.slot(slot + 1)) };

    assert_eq!(wait(consumer.0, gate.0, 2), S_OK);
    assert_eq!(signal(consumer.0, completed.0, 7), S_OK);
    assert_eq!(crate::fence::signal(gate.0, 1), S_OK);
    assert_eq!(crate::fence::value(completed.0), 0);
    assert_eq!(crate::fence::signal(gate.0, 2), S_OK);
    let deadline = Instant::now() + TIMEOUT;
    while crate::fence::value(completed.0) == 0 && Instant::now() < deadline {
        sleep(Duration::from_millis(1));
    }
    assert_eq!(crate::fence::value(completed.0), 7);
}

fn list(kind: u32, newer: bool) -> GuestObject {
    let mut allocator = null();
    assert_eq!(
        create_allocator(null(), kind, &ALLOCATOR_IIDS[0], &mut allocator),
        S_OK
    );
    let allocator = GuestObject(allocator);
    let mut result = null();
    assert_eq!(
        new_list(kind, allocator.0, null(), &LIST_IIDS[0], &mut result),
        S_OK
    );
    // Select the guest interface independently of the global title profile.
    // The test owns the only reference and restores its count below.
    unsafe {
        (*result.cast_mut().cast::<List>()).object = Object::new(if newer {
            &NEWER_LIST_FUNCTIONS
        } else {
            &LIST_FUNCTIONS
        });
    }
    crate::object::add_ref(result);
    assert!(super::host_list(result).is_some());
    GuestObject(result)
}

fn submit(queue: &GuestObject, list: &GuestObject) {
    assert_eq!(close(list.0), S_OK);
    let execute: extern "system" fn(This, u32, *const This) = unsafe { transmute(queue.slot(10)) };
    execute(queue.0, 1, &list.0);
}

struct GuestWords {
    word: AtomicU64,
    count: AtomicU64,
}

impl GuestWords {
    const fn new(word: u64) -> Self {
        Self {
            word: AtomicU64::new(word),
            count: AtomicU64::new(0),
        }
    }

    fn address(&self) -> u64 {
        self.word.as_ptr() as u64
    }

    fn count(&self) -> u64 {
        self.count.load(Ordering::Acquire)
    }

    fn increment_after(&'static self, list: &GuestObject) {
        static ONE: u64 = 1;
        defer_write(
            list.0,
            self.count.as_ptr() as u64,
            Written::Add((&raw const ONE) as usize),
            8,
        );
    }
}

fn submit_wait32(queue: &GuestObject, newer: bool, words: &'static GuestWords, mask: u32) {
    submit_wait32_of(queue, DIRECT, newer, words, mask);
}

fn submit_wait32_of(queue: &GuestObject, kind: u32, newer: bool, words: &'static GuestWords, mask: u32) {
    let list = list(kind, newer);
    let wait: extern "system" fn(This, u64, u32, u32, u32, u32) =
        unsafe { transmute(list.slot(if newer { 73 } else { 71 })) };
    wait(list.0, words.address(), EQUAL, 1, mask, 0);
    words.increment_after(&list);
    submit(queue, &list);
}

fn pump() {
    release_held(false, Releaser::Queue);
}

fn check_runs_once(host: &Host, words: &GuestWords, case: &str) {
    let deadline = Instant::now() + TIMEOUT;
    while words.count() == 0 && Instant::now() < deadline {
        pump();
        sleep(Duration::from_millis(1));
    }
    assert_eq!(words.count(), 1, "{case}");
    let signalled = queue_state(host, GRAPHICS).signalled;
    pump();
    assert_eq!(
        queue_state(host, GRAPHICS).signalled,
        signalled,
        "{case}: repeat poll"
    );
    assert_eq!(words.count(), 1, "{case}: repeat poll");
    println!("{case}: guest counter 1 after the command and after a repeat poll");
}

fn check_held(host: &Host, words: &GuestWords, signalled: u64, case: &str) {
    pump();
    assert_eq!(words.count(), 0, "{case}");
    assert_eq!(
        queue_state(host, GRAPHICS).signalled,
        signalled,
        "{case}: consumer submitted"
    );
    println!("{case}: guest counter 0 after processing ready work");
}

fn check_gpu_producer(host: &Host, consumer: &GuestObject) {
    // The relay can retain these addresses until completion, including
    // when an assertion fails on the test thread.
    static WORDS: GuestWords = GuestWords::new(0x0001_0000);

    let producer = queue(COMPUTE_KIND);
    let producer_list = list(COMPUTE_KIND, false);
    let graphics_before = queue_state(host, GRAPHICS).signalled;
    submit_wait32(consumer, false, &WORDS, 0xffff);
    check_held(
        host,
        &WORDS,
        graphics_before,
        "cross-queue wait before the producer",
    );

    let write: extern "system" fn(This, u64, u32, u32, u32) =
        unsafe { transmute(producer_list.slot(69)) };
    write(producer_list.0, WORDS.address(), 0x1234_0001, 0, 0);

    let compute_before = queue_state(host, COMPUTE).signalled;
    let gate = QueueGate::new(host, COMPUTE, TIMEOUT);
    submit(&producer, &producer_list);

    let compute = queue_state(host, COMPUTE);
    let graphics = queue_state(host, GRAPHICS);
    assert!(
        compute.signalled > compute_before,
        "producer was not submitted"
    );
    assert!(
        graphics.signalled > graphics_before,
        "pending masked write did not release the consumer"
    );
    assert!(
        compute_before < graphics.waited_for_other
            && graphics.waited_for_other <= compute.signalled,
        "consumer did not wait for the producer's fence: {compute:?}, {graphics:?}",
    );
    assert!(
        compute.completed < graphics.waited_for_other,
        "producer finished before the gate opened"
    );
    assert!(
        graphics.completed < graphics.signalled,
        "consumer finished while the gate was closed"
    );
    assert_eq!(WORDS.count(), 0, "consumer ran while the gate was closed");
    assert!(
        gate.is_closed(),
        "the test gate timed out during submission"
    );
    println!(
        "cross-queue wait: producer and consumer submitted, guest counter 0 with producer held"
    );

    let deferred = fence();
    assert!(crate::host::late_signal(deferred.0 as usize, 7));
    let refs = crate::object::add_ref(deferred.0);
    crate::object::release(deferred.0);
    assert_eq!(refs, 3, "the relay must hold its own fence reference");
    drop(deferred);
    drop(gate);
    check_runs_once(host, &WORDS, "cross-queue wait after producer completion");
}

#[test]
#[ignore = "requires LARP_DEFER_LISTS=0 and D3D12 enhanced barriers with two host queues"]
fn wait32_mask_on_guest_queues() {
    let _guard = QUEUE_TEST.lock().unwrap_or_else(|e| e.into_inner());
    let host = host().expect("a D3D12 device with enhanced barriers");
    println!("D3D12 adapter: {}", adapter_name(host));
    assert!(!super::thin::on(), "set LARP_DEFER_LISTS=0 for direct host-list recording");
    assert!(late(), "test requires deferred submissions");
    assert_eq!(
        for_kind(COMPUTE_KIND),
        COMPUTE,
        "test requires separate host queues"
    );
    let consumer = queue(DIRECT);

    static LEGACY: GuestWords = GuestWords::new(0xabcd_0001);
    static NEWER: GuestWords = GuestWords::new(0xabcd_0001);
    submit_wait32(&consumer, false, &LEGACY, 0xffff);
    check_runs_once(host, &LEGACY, "legacy table masked EQUAL");
    submit_wait32(&consumer, true, &NEWER, 0xffff);
    check_runs_once(host, &NEWER, "newer table masked EQUAL");

    static CPU_PUBLISHED: GuestWords = GuestWords::new(0x0001_0000);
    let before = queue_state(host, GRAPHICS).signalled;
    submit_wait32(&consumer, false, &CPU_PUBLISHED, 0xffff);
    check_held(
        host,
        &CPU_PUBLISHED,
        before,
        "masked EQUAL with only high bits set",
    );
    CPU_PUBLISHED.word.store(0x1234_0001, Ordering::Release);
    check_runs_once(host, &CPU_PUBLISHED, "masked EQUAL after CPU publication");

    static WIDE: GuestWords = GuestWords::new(0x0000_0002_0000_0001);
    let wide_list = list(DIRECT, false);
    let wait: extern "system" fn(This, u64, u32, u64, u32) =
        unsafe { transmute(wide_list.slot(72)) };
    let reference = 0x0000_0001_0000_0001;
    wait(wide_list.0, WIDE.address(), EQUAL, reference, 0);
    WIDE.increment_after(&wide_list);
    let before = queue_state(host, GRAPHICS).signalled;
    submit(&consumer, &wide_list);
    check_held(host, &WIDE, before, "64-bit EQUAL with differing high bits");
    WIDE.word.store(reference, Ordering::Release);
    check_runs_once(host, &WIDE, "64-bit EQUAL after exact CPU publication");

    check_gpu_producer(host, &consumer);

    static ZERO_MASK: GuestWords = GuestWords::new(0xffff_ffff);
    let before = queue_state(host, GRAPHICS).signalled;
    submit_wait32(&consumer, false, &ZERO_MASK, 0);
    check_held(
        host,
        &ZERO_MASK,
        before,
        "zero mask with a nonzero reference",
    );
}

/// LinkoArts (larp #6286), on a card: a present on one queue does not send
/// to the card what another queue holds behind a wait for a memory value;
/// the value's store does.
#[test]
#[ignore = "requires LARP_DEFER_LISTS=0 and a D3D12 adapter with enhanced barriers"]
fn present_x_keeps_other_address_wait() {
    let _guard = QUEUE_TEST.lock().unwrap_or_else(|e| e.into_inner());
    let Some(host) = host() else {
        println!("skipping: no D3D12 device with enhanced barriers");
        return;
    };
    println!("D3D12 adapter: {}", adapter_name(host));
    assert!(!super::thin::on(), "set LARP_DEFER_LISTS=0 for direct host-list recording");
    static WORDS: GuestWords = GuestWords::new(0);
    let progress = fence();
    let presenting = queue(DIRECT);
    let consumer = queue(COMPUTE_KIND);
    let independent = queue(DIRECT);
    submit_wait32_of(&consumer, COMPUTE_KIND, false, &WORDS, u32::MAX);

    // What was sent is let finish before the count is read, so that a
    // release too early is not hidden by the time the card takes.
    let read_count = || {
        crate::host::settle_for_fence();
        WORDS.count()
    };
    let host_queue = if late() { for_kind(COMPUTE_KIND) } else { GRAPHICS };
    let submissions = || queue_state(host, host_queue).signalled;
    let before = read_count();
    let before_submissions = submissions();
    present_x(&presenting);
    let first = read_count();
    let first_submissions = submissions();
    queue_signal(&independent, &progress, 3);
    let between = (read_count(), completed(&progress));
    present_x(&presenting);
    let second = read_count();
    let second_submissions = submissions();

    WORDS.word.store(1, Ordering::Release);
    let deadline = Instant::now() + TIMEOUT;
    while WORDS.count() == 0 && Instant::now() < deadline {
        sleep(Duration::from_millis(1));
    }
    let after_write = WORDS.count();
    pump();
    let after_recheck = read_count();
    println!(
        "guest counter: {before} before the present, {first} after the first present, {} at independent progress {}, {second} after the second present, {after_write} after the store, {after_recheck} after a repeat poll",
        between.0, between.1
    );
    assert_eq!(
        (before, first, between, second, after_write, after_recheck),
        (0, 0, (0, 3), 0, 1, 1)
    );
    assert_eq!((first_submissions, second_submissions), (before_submissions, before_submissions));
}

#[test]
fn masks_the_observed_word_only() {
    let word = 0x0000_0002_ABCD_0001_u64;
    use super::ValueWait;

    let wait = ValueWait {
        address: std::ptr::from_ref(&word) as u64,
        comparison: 3,
        reference: 1,
        mask: Some(0xffff),
    };
    assert!(wait.met());
    assert!(wait.holds_for(word));

    let unmasked_reference = ValueWait {
        reference: 0xABCD_0001,
        ..wait
    };
    assert!(!unmasked_reference.met());
    assert!(!unmasked_reference.holds_for(word));

    let zero_mask = ValueWait {
        mask: Some(0),
        ..wait
    };
    assert!(!zero_mask.holds_for(u64::MAX));
    let zero_reference = ValueWait {
        reference: 0,
        ..zero_mask
    };
    assert!(zero_reference.holds_for(u64::MAX));
}
