//! The Rust log trampoline (scoping §3.1): it takes no lock, so the setter on one thread cannot
//! deadlock against threads that log through the callback, and a panic in the callback is caught
//! before it reaches the library. Its own process: the log level and callback are process-global.

use docling_pdf::{page_count, set_log_callback, set_log_level, ErrorKind, LogLevel, Source};
use std::path::Path;
use std::sync::atomic::{AtomicBool, AtomicUsize, Ordering};
use std::sync::Mutex;
use std::thread;
use std::time::{Duration, Instant};

#[test]
fn trampoline_takes_no_lock_and_catches_panics() {
    let source = Source::from_file(
        Path::new(env!("CARGO_MANIFEST_DIR")).join("../../tests/conformance/slice.pdf"),
        None,
    )
    .unwrap();
    set_log_level(LogLevel::Info).unwrap(); // the load logs at INFO

    static CALLS: AtomicUsize = AtomicUsize::new(0);
    let hook = std::panic::take_hook();
    std::panic::set_hook(Box::new(|_| {})); // quiet: the panics below are expected
    set_log_callback(Some(Box::new(|_, _| {
        CALLS.fetch_add(1, Ordering::Relaxed);
        panic!("from the log callback");
    })))
    .unwrap();
    assert_eq!(page_count(&source).unwrap(), 2);
    set_log_callback(None).unwrap();
    std::panic::set_hook(hook);
    assert!(
        CALLS.load(Ordering::Relaxed) > 0,
        "the callback was not called"
    );

    // setters on this thread while four threads log through the callback; the trampoline swallows
    // a panic, so the callback records what it saw and the asserts run after the threads join
    static TOGGLED_CALLS: AtomicUsize = AtomicUsize::new(0);
    static EMPTY_MESSAGES: AtomicUsize = AtomicUsize::new(0);
    let stop = AtomicBool::new(false);
    thread::scope(|s| {
        for _ in 0..4 {
            s.spawn(|| {
                while !stop.load(Ordering::Relaxed) {
                    page_count(&source).unwrap();
                }
            });
        }
        // at least 500 toggles, then on until a callback has run (bounded)
        let start = Instant::now();
        for i in 0.. {
            if i >= 500
                && (TOGGLED_CALLS.load(Ordering::Relaxed) > 0
                    || start.elapsed() > Duration::from_secs(30))
            {
                break;
            }
            set_log_callback(Some(Box::new(|_, message| {
                TOGGLED_CALLS.fetch_add(1, Ordering::Relaxed);
                if message.is_empty() {
                    EMPTY_MESSAGES.fetch_add(1, Ordering::Relaxed);
                }
            })))
            .unwrap();
            set_log_callback(None).unwrap();
        }
        stop.store(true, Ordering::Relaxed);
    });
    assert!(
        TOGGLED_CALLS.load(Ordering::Relaxed) > 0,
        "no callback ran while the setters toggled"
    );
    assert_eq!(
        EMPTY_MESSAGES.load(Ordering::Relaxed),
        0,
        "an empty message"
    );

    // L67 (1): from inside the callback, the setters are refused instead of freeing the running
    // closure or editing the logger's callback list. Statics only, so the bite fails cleanly.
    static REFUSED: Mutex<Vec<ErrorKind>> = Mutex::new(Vec::new());
    static ONCE: AtomicBool = AtomicBool::new(false);
    set_log_callback(Some(Box::new(|_, _| {
        if ONCE.swap(true, Ordering::SeqCst) {
            return;
        }
        let level = set_log_level(LogLevel::Error).map_err(|e| e.kind);
        let unset = set_log_callback(None).map_err(|e| e.kind);
        REFUSED
            .lock()
            .unwrap()
            .extend([level.err(), unset.err()].into_iter().flatten());
    })))
    .unwrap();
    page_count(&source).unwrap();
    set_log_callback(None).unwrap(); // outside the callback: allowed
    assert_eq!(
        *REFUSED.lock().unwrap(),
        [ErrorKind::InvalidArgument, ErrorKind::InvalidArgument]
    );
    set_log_level(LogLevel::Fatal).unwrap();
}
