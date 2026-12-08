use crate::error::{call, Error, ErrorKind, Result};
use crate::handle::Handle;
use crate::info::DocumentInfo;
use crate::page::{Page, RenderConfig};
use crate::{c_path, c_string, require_abi};
use docling_pdf_sys as sys;
use std::path::Path;
use std::ptr;
use std::sync::{Arc, Mutex, MutexGuard, PoisonError};

/// Immutable input bytes and an optional password (spec §4). Clone = retain.
#[derive(Clone)]
pub struct Source(pub(crate) Handle<sys::dpdf_source_t>);

// Read-only once created (spec §1.4).
unsafe impl Send for Source {}
unsafe impl Sync for Source {}

/// A password of a [`Source`] or of [`PdfEditor::encrypt`](crate::PdfEditor::encrypt) (spec §4,
/// 4f.1): text, prepared when the source is made (SASLprep, then Latin-1, then the raw UTF-8, each
/// tried by the parser, `page_count` and an editor only after a wrong password), or bytes, used as
/// given. A NUL byte in either is `InvalidArgument`.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Password<'a> {
    Text(&'a str),
    Bytes(&'a [u8]),
}

impl Password<'_> {
    /// The C kind and the bytes.
    pub(crate) fn raw(&self) -> (i32, &[u8]) {
        match self {
            Password::Text(t) => (sys::DPDF_PASSWORD_TEXT, t.as_bytes()),
            Password::Bytes(b) => (sys::DPDF_PASSWORD_BYTES, b),
        }
    }
}

impl Source {
    /// Reads the file once, now. The password is text: a parser passes it to the PDF reader
    /// unchanged, an editor prepares it (spec §4).
    pub fn from_file(path: impl AsRef<Path>, password: Option<&str>) -> Result<Source> {
        require_abi()?;
        let path = c_path(path.as_ref())?;
        let password = password.map(c_string).transpose()?;
        let pw = password.as_ref().map_or(ptr::null(), |p| p.as_ptr());
        Handle::create(|out, err| unsafe {
            sys::dpdf_source_from_file(path.as_ptr(), pw, out, err)
        })
        .map(Source)
    }

    /// Copies the bytes once, now; `data` may go afterwards.
    pub fn from_bytes(data: &[u8], password: Option<&str>) -> Result<Source> {
        require_abi()?;
        let password = password.map(c_string).transpose()?;
        let pw = password.as_ref().map_or(ptr::null(), |p| p.as_ptr());
        Handle::create(|out, err| unsafe {
            sys::dpdf_source_from_bytes(data.as_ptr().cast(), data.len(), pw, out, err)
        })
        .map(Source)
    }

    /// As [`from_file`](Self::from_file), with a text or bytes password (4f.1).
    pub fn from_file_with_password(
        path: impl AsRef<Path>,
        password: Password<'_>,
    ) -> Result<Source> {
        require_abi()?;
        let path = c_path(path.as_ref())?;
        let (kind, pw) = password.raw();
        Handle::create(|out, err| {
            // SAFETY: `path` and `pw` live across the call (an empty slice's pointer is never
            // NULL); `out` and `err` are out-variables of `Handle::create`.
            unsafe {
                sys::dpdf_source_from_file_with_password(
                    path.as_ptr(),
                    kind,
                    pw.as_ptr(),
                    pw.len(),
                    out,
                    err,
                )
            }
        })
        .map(Source)
    }

    /// As [`from_bytes`](Self::from_bytes), with a text or bytes password (4f.1).
    pub fn from_bytes_with_password(data: &[u8], password: Password<'_>) -> Result<Source> {
        require_abi()?;
        let (kind, pw) = password.raw();
        Handle::create(|out, err| {
            // SAFETY: `data` and `pw` live across the call; `out` and `err` are out-variables.
            unsafe {
                sys::dpdf_source_from_bytes_with_password(
                    data.as_ptr().cast(),
                    data.len(),
                    kind,
                    pw.as_ptr(),
                    pw.len(),
                    out,
                    err,
                )
            }
        })
        .map(Source)
    }

    /// The source's bytes, borrowed from it (no copy; the source retains them, L54).
    ///
    /// ```compile_fail,E0716
    /// # fn f(editor: &docling_pdf::PdfEditor) -> docling_pdf::Result<()> {
    /// let bytes = editor.to_bytes()?.bytes(); // borrowed from a temporary source
    /// println!("{}", bytes.len());
    /// # Ok(()) }
    /// ```
    pub fn bytes(&self) -> &[u8] {
        let (mut data, mut size) = (ptr::null(), 0);
        // SAFETY: a live source and two out-variables; it cannot fail on them.
        unsafe { sys::dpdf_source_bytes(self.0.as_ptr(), &mut data, &mut size) };
        if size == 0 {
            return &[];
        }
        // SAFETY: the source's bytes are immutable and live as long as the source, which `&self`
        // borrows for the slice's lifetime.
        unsafe { std::slice::from_raw_parts(data, size) }
    }

    /// Fills `password_supplied` of a password error.
    pub(crate) fn load_error(&self, mut e: Error) -> Error {
        if e.kind == ErrorKind::Password {
            let mut has = false;
            unsafe { sys::dpdf_source_has_password(self.0.as_ptr(), &mut has) };
            e.password_supplied = Some(has);
        }
        e
    }
}

/// A loaded document of a [`Parser`].
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash, PartialOrd, Ord)]
pub struct DocumentId(pub u64);

/// [`Parser::new`]'s options (today's Python defaults).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct ParserOptions {
    /// Worker threads, ≥ 1.
    pub threads: i32,
    /// Finished results queued for the consumer, ≥ 1 (spec §6.2).
    pub max_pending_results: i32,
    /// After every n-th decoded page, return freed heap memory to the system (process-wide,
    /// spec §5); 0 off, ≥ 0.
    pub release_native_memory_every_n_pages: i32,
}

impl Default for ParserOptions {
    fn default() -> Self {
        ParserOptions {
            threads: 4,
            max_pending_results: 32,
            release_native_memory_every_n_pages: 0,
        }
    }
}

/// The C calls on a parser and its runs, one at a time (spec §1.4); `cancel` bypasses it.
type Calls = Arc<Mutex<()>>;

fn lock(calls: &Calls) -> MutexGuard<'_, ()> {
    calls.lock().unwrap_or_else(PoisonError::into_inner)
}

/// The threaded parser (spec §5). Not `Clone`; dropping it stops and joins the workers, or
/// leaves that to its last [`Run`].
pub struct Parser {
    handle: Handle<sys::dpdf_parser_t>,
    calls: Calls,
}

// Used by one thread at a time; the C bookkeeping lets the last release come from any thread.
unsafe impl Send for Parser {}

impl Parser {
    pub fn new(options: ParserOptions) -> Result<Parser> {
        require_abi()?;
        let handle = Handle::create(|out, err| unsafe {
            sys::dpdf_parser_create(
                options.threads,
                options.max_pending_results,
                options.release_native_memory_every_n_pages,
                out,
                err,
            )
        })?;
        Ok(Parser {
            handle,
            calls: Calls::default(),
        })
    }

    /// Loads a source before or between runs; refused while a run is running.
    pub fn load(&self, source: &Source) -> Result<DocumentId> {
        let _calls = lock(&self.calls);
        let mut doc = 0;
        call(|err| unsafe {
            sys::dpdf_parser_load(self.handle.as_ptr(), source.0.as_ptr(), &mut doc, err)
        })
        .map_err(|e| source.load_error(e))?;
        Ok(DocumentId(doc))
    }

    /// Frees the document's parsed structure; pages already returned stay valid. Refused while
    /// pages of a run are outstanding.
    pub fn unload(&self, doc: DocumentId) -> Result<()> {
        let _calls = lock(&self.calls);
        call(|err| unsafe { sys::dpdf_parser_unload(self.handle.as_ptr(), doc.0, err) })
    }

    pub fn page_count(&self, doc: DocumentId) -> Result<i32> {
        let _calls = lock(&self.calls);
        let mut n = 0;
        call(|err| unsafe {
            sys::dpdf_parser_page_count(self.handle.as_ptr(), doc.0, &mut n, err)
        })?;
        Ok(n)
    }

    /// A snapshot of the document's document-level data, built now (spec §5.1); it outlives the
    /// document, the run and the parser. Allowed whenever the document is loaded, also during a
    /// run; like every parser call it waits while another thread is inside the run's `next`.
    pub fn document_info(&self, doc: DocumentId) -> Result<DocumentInfo> {
        let _calls = lock(&self.calls);
        Handle::create(|out, err| unsafe {
            sys::dpdf_parser_document_info(self.handle.as_ptr(), doc.0, out, err)
        })
        .map(DocumentInfo)
    }

    /// Starts a run over `requests` (at least one); one running run at a time, and a new run
    /// detaches the previous, finished one. The run retains the parser.
    pub fn run(&self, requests: &[PageRequest]) -> Result<Run> {
        let owned = requests
            .iter()
            .map(PageRequest::to_c)
            .collect::<Result<Vec<_>>>()?;
        let handles: Vec<*const sys::dpdf_request_t> =
            owned.iter().map(|q| q.0 as *const _).collect();
        let _calls = lock(&self.calls);
        let handle = Handle::create(|out, err| unsafe {
            sys::dpdf_run_create(
                self.handle.as_ptr(),
                handles.as_ptr(),
                handles.len(),
                out,
                err,
            )
        })?;
        Ok(Run {
            handle,
            calls: Arc::clone(&self.calls),
            ended: false,
        })
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
enum Selection {
    All,
    Range(i32, i32),
    Pages(Vec<i32>),
}

/// The cell frame of [`DecodeOptions::page_boundary`].
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
#[repr(i32)]
pub enum PageBoundary {
    Crop = sys::DPDF_BOX_CROP,
    Media = sys::DPDF_BOX_MEDIA,
}

/// How a request's pages are decoded (spec §6.1); `Default` is the engine's defaults. Content
/// switched off reads as `MissingContent`.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct DecodeOptions {
    /// Keep what [`Page::render`] needs; refused at [`Parser::run`] with `keep_shapes` or
    /// `keep_bitmaps` off.
    pub renderable: bool,
    pub keep_shapes: bool,
    pub keep_bitmaps: bool,
    /// The cells' clip box, also without shapes.
    pub keep_clips: bool,
    pub keep_char_cells: bool,
    /// Also [`TextMode::Layout`](crate::TextMode::Layout).
    pub create_word_cells: bool,
    /// Also [`TextMode::Plain`](crate::TextMode::Plain).
    pub create_line_cells: bool,
    /// `GLYPH<...>` instead of U+FFFD for an unmapped glyph.
    pub keep_glyphs: bool,
    /// Typographic dashes and the minus sign to `-`.
    pub char_normalization: bool,
    pub apply_actual_text: bool,
    pub remove_duplicate_cells: bool,
    pub page_boundary: PageBoundary,
    /// A narrower clip path does not clip an image; finite, `>= 0`.
    pub min_visible_clip_extent: f64,
    /// Keep the image bytes for [`Page::encoded_images`].
    pub keep_image_bytes: bool,
    /// A page with more shape rows (subpaths) fails with [`ErrorKind::OverLimit`]; `None`: no cap.
    ///
    /// [`ErrorKind::OverLimit`]: crate::ErrorKind::OverLimit
    pub max_num_lines: Option<u32>,
    /// A page with more image rows fails with [`ErrorKind::OverLimit`]; `None`: no cap.
    ///
    /// [`ErrorKind::OverLimit`]: crate::ErrorKind::OverLimit
    pub max_num_bitmaps: Option<u32>,
    /// Render the pages with this config in the worker, after decoding; a later
    /// [`Page::render_with`] that matches it returns that image. Needs `renderable`; refused with
    /// a crop. Images are decoded for its scale (a finer render decodes them again).
    pub eager: Option<RenderConfig>,
}

impl Default for DecodeOptions {
    fn default() -> Self {
        DecodeOptions {
            renderable: false,
            keep_shapes: true,
            keep_bitmaps: true,
            keep_clips: true,
            keep_char_cells: true,
            create_word_cells: true,
            create_line_cells: true,
            keep_glyphs: false,
            char_normalization: true,
            apply_actual_text: true,
            remove_duplicate_cells: true,
            page_boundary: PageBoundary::Crop,
            min_visible_clip_extent: 1e-3,
            keep_image_bytes: false,
            max_num_lines: None,
            max_num_bitmaps: None,
            eager: None,
        }
    }
}

/// One document, a selection of its pages (1-based) and how to decode them (spec §6.1).
#[derive(Clone, Debug, PartialEq)]
pub struct PageRequest {
    doc: DocumentId,
    selection: Selection,
    options: DecodeOptions,
}

pub(crate) struct CRequest(pub(crate) *mut sys::dpdf_request_t);

impl Drop for CRequest {
    fn drop(&mut self) {
        unsafe { sys::dpdf_request_release(self.0) }
    }
}

impl PageRequest {
    /// Every page, parse-only.
    pub fn all(doc: DocumentId) -> PageRequest {
        PageRequest {
            doc,
            selection: Selection::All,
            options: DecodeOptions::default(),
        }
    }

    /// Pages `first..=last`; a `last` beyond the document is clipped.
    pub fn range(doc: DocumentId, first: i32, last: i32) -> PageRequest {
        PageRequest {
            doc,
            selection: Selection::Range(first, last),
            options: DecodeOptions::default(),
        }
    }

    /// These pages, sorted and de-duplicated.
    pub fn pages(doc: DocumentId, pages: &[i32]) -> PageRequest {
        PageRequest {
            doc,
            selection: Selection::Pages(pages.to_vec()),
            options: DecodeOptions::default(),
        }
    }

    /// Keep what [`Page::render`] needs ([`DecodeOptions::renderable`]).
    pub fn renderable(mut self, renderable: bool) -> PageRequest {
        self.options.renderable = renderable;
        self
    }

    /// Render the pages eagerly with `config` ([`DecodeOptions::eager`]).
    pub fn eager(mut self, config: RenderConfig) -> PageRequest {
        self.options.eager = Some(config);
        self
    }

    /// All decode options at once, `renderable` included.
    pub fn options(mut self, options: DecodeOptions) -> PageRequest {
        self.options = options;
        self
    }

    pub fn document(&self) -> DocumentId {
        self.doc
    }

    pub(crate) fn to_c(&self) -> Result<CRequest> {
        let mut out = ptr::null_mut();
        call(|err| unsafe { sys::dpdf_request_create(self.doc.0, &mut out, err) })?;
        let q = CRequest(out);
        match &self.selection {
            Selection::All => {}
            Selection::Range(first, last) => {
                call(|err| unsafe { sys::dpdf_request_set_range(q.0, *first, *last, err) })?
            }
            Selection::Pages(pages) => call(|err| unsafe {
                sys::dpdf_request_set_pages(q.0, pages.as_ptr(), pages.len(), err)
            })?,
        }
        let o = &self.options;
        type SetBool = unsafe extern "C" fn(
            *mut sys::dpdf_request_t,
            bool,
            *mut *mut sys::dpdf_error_t,
        ) -> sys::dpdf_status;
        let flags: [(SetBool, bool); 12] = [
            (sys::dpdf_request_set_renderable, o.renderable),
            (sys::dpdf_request_set_keep_shapes, o.keep_shapes),
            (sys::dpdf_request_set_keep_bitmaps, o.keep_bitmaps),
            (sys::dpdf_request_set_keep_clips, o.keep_clips),
            (sys::dpdf_request_set_keep_char_cells, o.keep_char_cells),
            (sys::dpdf_request_set_create_word_cells, o.create_word_cells),
            (sys::dpdf_request_set_create_line_cells, o.create_line_cells),
            (sys::dpdf_request_set_keep_glyphs, o.keep_glyphs),
            (
                sys::dpdf_request_set_char_normalization,
                o.char_normalization,
            ),
            (sys::dpdf_request_set_apply_actual_text, o.apply_actual_text),
            (
                sys::dpdf_request_set_remove_duplicate_cells,
                o.remove_duplicate_cells,
            ),
            (sys::dpdf_request_set_keep_image_bytes, o.keep_image_bytes),
        ];
        for (set, value) in flags {
            call(|err| unsafe { set(q.0, value, err) })?;
        }
        call(|err| unsafe {
            sys::dpdf_request_set_page_boundary(q.0, o.page_boundary as i32, err)
        })?;
        call(|err| unsafe {
            sys::dpdf_request_set_min_visible_clip_extent(q.0, o.min_visible_clip_extent, err)
        })?;
        // -1 is no cap; a cap beyond i32 is none in practice
        let cap = |max: Option<u32>| max.map_or(-1, |n| i32::try_from(n).unwrap_or(i32::MAX));
        call(|err| unsafe { sys::dpdf_request_set_max_num_lines(q.0, cap(o.max_num_lines), err) })?;
        call(|err| unsafe {
            sys::dpdf_request_set_max_num_bitmaps(q.0, cap(o.max_num_bitmaps), err)
        })?;
        if let Some(eager) = &o.eager {
            let c = eager.to_c()?;
            call(|err| unsafe { sys::dpdf_request_set_eager_render(q.0, c.0, err) })?;
        }
        Ok(q)
    }
}

/// One result of a run: a page, or the error of one page (the run goes on).
#[derive(Debug)]
pub struct PageResult {
    document: DocumentId,
    page_number: i32,
    page: Result<Page>,
}

impl PageResult {
    pub fn document(&self) -> DocumentId {
        self.document
    }

    /// 1-based.
    pub fn page_number(&self) -> i32 {
        self.page_number
    }

    /// The page, or its error (its page-error category, with the page number).
    pub fn page(&self) -> Result<&Page, &Error> {
        self.page.as_ref()
    }

    pub fn into_page(self) -> Result<Page> {
        self.page
    }

    pub fn error(&self) -> Option<&Error> {
        self.page.as_ref().err()
    }
}

/// A run (spec §6.2): an iterator over its results by `&mut` (one consumer), in completion
/// order. A fatal run yields one `Err` and ends; done and cancelled runs simply end (A4).
/// `Send`, not `Sync` and not `Clone`: other threads cancel through a [`Canceller`] (L62 (b)).
/// Dropping it cancels it.
pub struct Run {
    handle: Handle<sys::dpdf_run_t>,
    calls: Calls,
    ended: bool, // by an error: the iterator is fused
}

unsafe impl Send for Run {}

/// Cancels a run from any thread, also while another thread waits in its `next` (spec §1.4).
/// Retains the run; calls on a finished or detached run are no-ops.
#[derive(Clone)]
pub struct Canceller(Handle<sys::dpdf_run_t>);

unsafe impl Send for Canceller {}
unsafe impl Sync for Canceller {}

fn cancel(run: &Handle<sys::dpdf_run_t>) -> Result<()> {
    call(|err| unsafe { sys::dpdf_run_cancel(run.as_ptr(), err) })
}

fn cancel_document(run: &Handle<sys::dpdf_run_t>, doc: DocumentId) -> Result<()> {
    call(|err| unsafe { sys::dpdf_run_cancel_document(run.as_ptr(), doc.0, err) })
}

impl Canceller {
    /// Drops every undelivered page; the run's iteration then ends.
    pub fn cancel(&self) -> Result<()> {
        cancel(&self.0)
    }

    /// Drops one document's undelivered pages; the run goes on with the others.
    pub fn cancel_document(&self, doc: DocumentId) -> Result<()> {
        cancel_document(&self.0, doc)
    }
}

impl Run {
    /// The sum of the selection sizes, unchanged by cancel.
    pub fn total(&self) -> i64 {
        let mut n = 0;
        unsafe { sys::dpdf_run_total(self.handle.as_ptr(), &mut n) };
        n
    }

    pub fn cancel(&self) -> Result<()> {
        cancel(&self.handle)
    }

    pub fn cancel_document(&self, doc: DocumentId) -> Result<()> {
        cancel_document(&self.handle, doc)
    }

    pub fn canceller(&self) -> Canceller {
        Canceller(self.handle.clone())
    }
}

impl Iterator for Run {
    type Item = Result<PageResult>;

    fn next(&mut self) -> Option<Result<PageResult>> {
        if self.ended {
            return None;
        }
        let (mut state, mut doc, mut page_number) = (0, 0, 0);
        let (mut page, mut err) = (ptr::null_mut(), ptr::null_mut());
        let status = {
            let _calls = lock(&self.calls);
            unsafe {
                sys::dpdf_run_next(
                    self.handle.as_ptr(),
                    &mut state,
                    &mut doc,
                    &mut page_number,
                    &mut page,
                    &mut err,
                )
            }
        };
        if status != sys::DPDF_OK {
            self.ended = true;
            return Some(Err(unsafe { Error::take(status, err) }));
        }
        let page = match state {
            sys::DPDF_RUN_PAGE => Handle::adopt(page).map(Page),
            sys::DPDF_RUN_PAGE_ERROR => Err(unsafe { Error::take(sys::DPDF_ERR_UNKNOWN, err) }),
            sys::DPDF_RUN_DONE | sys::DPDF_RUN_CANCELLED => return None,
            other => {
                self.ended = true;
                return Some(Err(Error::new(
                    ErrorKind::Internal,
                    format!("unknown run state {other}"),
                )));
            }
        };
        Some(Ok(PageResult {
            document: DocumentId(doc),
            page_number,
            page,
        }))
    }
}

impl std::iter::FusedIterator for Run {}

impl Drop for Run {
    fn drop(&mut self) {
        // A Canceller may hold the last reference: end the run with its consumer.
        let _ = self.cancel();
    }
}
