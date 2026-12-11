//! Safe Rust API of docling-pdf over its C ABI. The normative description of every entry is
//! `docs/api/spec.md`; this crate is its Rust column.
//!
//! ```no_run
//! use docling_pdf::{CellKind, PageRequest, Parser, ParserOptions, Source};
//!
//! # fn main() -> docling_pdf::Result<()> {
//! let parser = Parser::new(ParserOptions::default())?;
//! let doc = parser.load(&Source::from_file("doc.pdf", None)?)?;
//! for result in parser.run(&[PageRequest::all(doc)])? {
//!     let result = result?; // Err: the run failed (fatal) and is over
//!     match result.page() {
//!         Ok(page) => println!("page {}: {} words", page.number(), page.cells(CellKind::WordCells)?.len()),
//!         Err(e) => println!("page {}: {e}", result.page_number()),
//!     }
//! }
//! # Ok(()) }
//! ```
//!
//! Pages arrive in completion order; no order is promised (L62). There is no random access to a
//! page of a parser: a page is read by running a request for it.
//!
//! # Threads (spec §1.4, L62 (b))
//!
//! [`Source`], [`Page`], the tables, the columns, [`Image`], [`EncodedImage`] and
//! [`DocumentInfo`] are `Send + Sync`; any number of threads may use one page at once (4c), and a
//! clone of a page retains the same page. [`Parser`] and [`Run`] are `Send` only; another thread cancels a run
//! through its [`Canceller`] (`Clone + Send + Sync`). A run iterates by `&mut`, so it has one
//! consumer:
//!
//! ```compile_fail,E0277
//! fn sync<T: Sync>() {}
//! sync::<docling_pdf::Run>();
//! ```
//!
//! ```compile_fail,E0277
//! fn sync<T: Sync>() {}
//! sync::<docling_pdf::Parser>();
//! ```
//!
//! [`PdfEditor`] is `Send + Sync` and not `Clone` (C++ is move-only): every call, edits included,
//! takes `&self` and is serialised by the editor's own lock, so threads share one editor by
//! reference or `Arc`. [`PdfEditorPage`] views are `Clone + Send + Sync` and retain their editor.
//!
//! ```compile_fail,E0599
//! fn f(editor: docling_pdf::PdfEditor) {
//!     let _ = editor.clone();
//! }
//! ```
//!
//! # Borrows (spec §1.8, L54)
//!
//! Handles retain what they need: a column retains its table, so it stays valid after every
//! other handle is gone. A slice, a `&str` row or image pixels borrow from the column or image
//! and cannot be taken from a temporary (see [`Column::as_slice`], [`TextColumn::get`],
//! [`Image::pixels`], [`EncodedImage::bytes`], [`DocumentInfo::xmp`], [`Source::bytes`]). The
//! editor's JSON texts, attachment bytes and view lists are owned copies (`String`, `Vec`);
//! [`PdfEditor::to_bytes`] returns [`Bytes`], which retains the written bytes (no password;
//! [`PdfEditor::source`] is the [`Source`] with the output password, L204 (5)).
//!
//! # Process state (spec §1.7)
//!
//! The log level, the log callback and the asset folder are process-global: set them at
//! startup, before the first parser.

mod editor;
mod error;
mod handle;
mod info;
mod page;
mod run;

pub use editor::{
    AppendOptions, Bytes, Colorspace, EditorOptions, EncryptionAlgorithm, FieldChanges,
    ObjectStreams, OutlineChanges, OutlineItem, OverlayOptions, PageBox, PageLabelStyle,
    PageLayout, PageMode, PageSize, PageSizeName, PdfEditor, PdfEditorAnnotationTable,
    PdfEditorPage, Picture, StandardFont, PERMIT_ACCESSIBILITY, PERMIT_ALL, PERMIT_ANNOTATE,
    PERMIT_ASSEMBLE, PERMIT_EXTRACT, PERMIT_FILL_FORMS, PERMIT_MODIFY, PERMIT_PRINT,
    PERMIT_PRINT_HIGH_QUALITY,
};
pub use error::{Error, ErrorKind, Result};
pub use info::{
    AttachmentTable, DestinationKind, DocumentInfo, Encryption, EncryptionMethod, InfoTable,
    NamedDestinationTable, OpenDestinationTable, OutlineTable, ScriptTable,
};
pub use page::{
    AnnotationTable, BoxTable, CellKind, CellTable, ColorModel, Column, ContentMask, Element,
    EncodedImage, Geometry, Image, ImageFormat, ImageTable, LinkTable, Page, PixelFormat, Rect,
    RenderConfig, ShapeLineOptions, ShapeTable, SpanColumn, TextColumn, TextMode, TextVisibility,
    TimingTable, WidgetTable,
};
pub use run::{
    Canceller, DecodeOptions, DocumentId, PageBoundary, PageRequest, PageResult, Parser,
    ParserOptions, Password, Run, Source,
};

use docling_pdf_sys as sys;
use error::call;
use std::cell::Cell;
use std::ffi::{c_char, c_void, CStr, CString};
use std::panic::{self, AssertUnwindSafe};
use std::path::Path;
use std::ptr;
use std::sync::{Mutex, PoisonError};

/// The library's ABI version; this crate requires its own (`0`: unfrozen until `1.0.0`).
pub fn abi_version() -> u32 {
    unsafe { sys::dpdf_abi_version() }
}

/// The library version, e.g. `"0.1.0"`.
pub fn version() -> &'static str {
    // a static UTF-8 string of the library, never NULL
    unsafe { std::ffi::CStr::from_ptr(sys::dpdf_version()) }
        .to_str()
        .expect("the library version is UTF-8")
}

pub(crate) fn require_abi() -> Result<()> {
    let found = abi_version();
    if found == sys::DPDF_ABI_VERSION as u32 {
        Ok(())
    } else {
        Err(Error::new(
            ErrorKind::Internal,
            format!(
                "libdocling_pdf has ABI {found}, this crate needs {}",
                sys::DPDF_ABI_VERSION
            ),
        ))
    }
}

pub(crate) fn c_string(s: &str) -> Result<CString> {
    CString::new(s).map_err(|_| Error::new(ErrorKind::InvalidArgument, "a string with a NUL byte"))
}

pub(crate) fn c_path(path: &Path) -> Result<CString> {
    let s = path.to_str().ok_or_else(|| {
        Error::new(
            ErrorKind::InvalidArgument,
            format!("{} is not UTF-8", path.display()),
        )
    })?;
    c_string(s)
}

#[derive(Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord, Hash)]
#[non_exhaustive]
#[repr(i32)]
pub enum LogLevel {
    Info = sys::DPDF_LOG_INFO,
    Warning = sys::DPDF_LOG_WARNING,
    Error = sys::DPDF_LOG_ERROR,
    Fatal = sys::DPDF_LOG_FATAL,
}

/// Process-global, startup only. The default is [`LogLevel::Error`]. (A level outside the enum
/// cannot be expressed, so the C `INVALID_ARGUMENT` for one cannot occur.) `InvalidArgument`
/// when called from the log callback.
pub fn set_log_level(level: LogLevel) -> Result<()> {
    require_abi()?;
    not_in_log_callback()?;
    call(|err| unsafe { sys::dpdf_set_log_level(level as i32, err) })
}

/// Process-global, startup only: refused once a parser was created. An existing directory with
/// `cmap-resources`, `encodings`, `fonts` and `glyphs`.
pub fn set_resources_dir(path: impl AsRef<Path>) -> Result<()> {
    require_abi()?;
    let path = c_path(path.as_ref())?;
    call(|err| unsafe { sys::dpdf_set_resources_dir(path.as_ptr(), err) })
}

/// The page count of a source without loading it into a parser.
pub fn page_count(source: &Source) -> Result<i32> {
    require_abi()?;
    let mut n = 0;
    call(|err| unsafe { sys::dpdf_page_count(source.0.as_ptr(), &mut n, err) })
        .map_err(|e| source.load_error(e))?;
    Ok(n)
}

/// A log callback: called on the thread that logs, often a worker, one call at a time. It must
/// not call docling-pdf; the log setters return `InvalidArgument` from inside it. A panic in it is
/// caught and dropped.
pub type LogCallback = Box<dyn Fn(LogLevel, &str) + Send + Sync>;

// The installed callback (a `*mut LogCallback`), for the setter only: the trampoline never takes
// this lock, because the library holds its logger's lock during the call (scoping §3.1).
static LOG_CALLBACK: Mutex<usize> = Mutex::new(0);

thread_local! {
    static IN_LOG_CALLBACK: Cell<bool> = const { Cell::new(false) };
}

// A setter called from the callback would free the running closure and edit the logger's
// callback list while the logger iterates it (L67 (1)).
fn not_in_log_callback() -> Result<()> {
    if IN_LOG_CALLBACK.with(Cell::get) {
        return Err(Error::new(
            ErrorKind::InvalidArgument,
            "called from the log callback",
        ));
    }
    Ok(())
}

unsafe extern "C" fn log_trampoline(user_data: *mut c_void, level: i32, message: *const c_char) {
    let callback = &*(user_data as *const LogCallback);
    let message = CStr::from_ptr(message).to_string_lossy();
    let level = match level {
        sys::DPDF_LOG_INFO => LogLevel::Info,
        sys::DPDF_LOG_WARNING => LogLevel::Warning,
        sys::DPDF_LOG_ERROR => LogLevel::Error,
        _ => LogLevel::Fatal,
    };
    let outer = IN_LOG_CALLBACK.with(|f| f.replace(true)); // restored: the callback may log
    let _ = panic::catch_unwind(AssertUnwindSafe(|| callback(level, &message)));
    IN_LOG_CALLBACK.with(|f| f.set(outer));
    // no unwind into C
}

/// Process-global, startup only. Records at or above the log level go to `callback` instead of
/// stderr; `None` restores stderr. Once this returns, the previous callback is not called again.
/// `InvalidArgument` when called from the log callback.
pub fn set_log_callback(callback: Option<LogCallback>) -> Result<()> {
    require_abi()?;
    not_in_log_callback()?;
    let new = callback.map_or(ptr::null_mut(), |c| Box::into_raw(Box::new(c)));
    let mut installed = LOG_CALLBACK.lock().unwrap_or_else(PoisonError::into_inner);
    let trampoline = if new.is_null() {
        None
    } else {
        Some(log_trampoline as _)
    };
    if let Err(e) = call(|err| unsafe { sys::dpdf_set_log_callback(trampoline, new.cast(), err) }) {
        if !new.is_null() {
            drop(unsafe { Box::from_raw(new) });
        }
        return Err(e);
    }
    let old = std::mem::replace(&mut *installed, new as usize) as *mut LogCallback;
    drop(installed);
    if !old.is_null() {
        drop(unsafe { Box::from_raw(old) }); // the library no longer calls it
    }
    Ok(())
}
