use crate::error::{call, Error, ErrorKind, Result};
use crate::handle::Handle;
use crate::info::DocumentInfo;
use crate::page::{table, table_len, Column, Element, Field, Page, Rect, SpanColumn, TextColumn};
use crate::run::{DecodeOptions, DocumentId, PageRequest, Password, Source};
use crate::{c_path, c_string, require_abi};
use docling_pdf_sys as sys;
use std::ffi::{c_char, CStr, CString};
use std::mem::size_of;
use std::path::Path;
use std::ptr;

/// [`PdfEditor::open`]'s options (spec §11).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct EditorOptions {
    /// A file that needed repairs is `Damaged` (F1).
    pub strict: bool,
    /// Every edit is `InvalidEdit` (F7).
    pub read_only: bool,
    /// An edit keeps `/PageLabels` (F6).
    pub preserve_page_labels: bool,
}

impl Default for EditorOptions {
    fn default() -> Self {
        EditorOptions {
            strict: false,
            read_only: false,
            preserve_page_labels: true,
        }
    }
}

/// [`PdfEditor::to_bytes`]'s document: the written bytes, retained (no copy); derefs to `[u8]`.
#[derive(Clone)]
pub struct Bytes(Source);

impl std::ops::Deref for Bytes {
    type Target = [u8];
    fn deref(&self) -> &[u8] {
        self.0.bytes()
    }
}

impl AsRef<[u8]> for Bytes {
    fn as_ref(&self) -> &[u8] {
        self
    }
}

impl EditorOptions {
    /// The C `DPDF_EDITOR_*` flags word.
    fn flags(&self) -> u32 {
        [
            (self.strict, sys::DPDF_EDITOR_STRICT),
            (self.read_only, sys::DPDF_EDITOR_READ_ONLY),
            (
                self.preserve_page_labels,
                sys::DPDF_EDITOR_PRESERVE_PAGE_LABELS,
            ),
        ]
        .iter()
        .filter(|(on, _)| *on)
        .fold(0, |flags, (_, bit)| flags | *bit as u32)
    }
}

/// [`PdfEditor::append`]'s options, Python's keyword arguments.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct AppendOptions {
    /// 1-based in the source, repeats allowed; `None`: every page; empty: none.
    pub page_nos: Option<Vec<i32>>,
    /// `None`: after the last page, resolved under the editor's lock.
    pub before_page_no: Option<i32>,
    /// The source's bookmarks that lead to a copied page, pointing at the copy.
    pub import_outline: bool,
    /// A new top-level bookmark above the copied pages (F2).
    pub outline_item: Option<String>,
}

impl Default for AppendOptions {
    fn default() -> Self {
        AppendOptions {
            page_nos: None,
            before_page_no: None,
            import_outline: true,
            outline_item: None,
        }
    }
}

/// [`PdfEditor::overlay_page`]'s options.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct OverlayOptions {
    /// `false`: under the page's content.
    pub over: bool,
    /// Centred and scaled into the page (not with `ctm`).
    pub fit: bool,
    /// The placement `a b c d e f`; `None`: identity.
    pub ctm: Option<[f64; 6]>,
    /// Clipped to the source page's crop box (F3).
    pub crop: bool,
    /// The media box grows to hold it (F3).
    pub expand: bool,
}

impl Default for OverlayOptions {
    fn default() -> Self {
        OverlayOptions {
            over: true,
            fit: false,
            ctm: None,
            crop: false,
            expand: false,
        }
    }
}

/// [`PdfEditor::encrypt`]'s algorithm (4f.1): the engine's five, by the security revision they
/// write.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
#[non_exhaustive]
#[repr(i32)]
pub enum EncryptionAlgorithm {
    /// R2
    Rc4_40 = sys::DPDF_ENCRYPT_RC4_40,
    /// R3
    Rc4_128 = sys::DPDF_ENCRYPT_RC4_128,
    /// R4
    Aes128 = sys::DPDF_ENCRYPT_AES_128,
    /// R5 (deprecated)
    Aes256R5 = sys::DPDF_ENCRYPT_AES_256_R5,
    /// R6, Python's default
    Aes256 = sys::DPDF_ENCRYPT_AES_256,
}

// What the user password allows (b7): the bits of `/P` (ISO 32000-1 table 22), as
// `DocumentInfo::encryption` reports them. Full-quality printing is `PERMIT_PRINT |
// PERMIT_PRINT_HIGH_QUALITY`, low resolution `PERMIT_PRINT` alone.
pub const PERMIT_PRINT: u32 = sys::DPDF_PERMIT_PRINT as u32;
pub const PERMIT_MODIFY: u32 = sys::DPDF_PERMIT_MODIFY as u32;
pub const PERMIT_EXTRACT: u32 = sys::DPDF_PERMIT_EXTRACT as u32;
pub const PERMIT_ANNOTATE: u32 = sys::DPDF_PERMIT_ANNOTATE as u32;
pub const PERMIT_FILL_FORMS: u32 = sys::DPDF_PERMIT_FILL_FORMS as u32;
pub const PERMIT_ACCESSIBILITY: u32 = sys::DPDF_PERMIT_ACCESSIBILITY as u32;
pub const PERMIT_ASSEMBLE: u32 = sys::DPDF_PERMIT_ASSEMBLE as u32;
pub const PERMIT_PRINT_HIGH_QUALITY: u32 = sys::DPDF_PERMIT_PRINT_HIGH_QUALITY as u32;
/// Every bit above, Python's default.
pub const PERMIT_ALL: u32 = sys::DPDF_PERMIT_ALL as u32;

/// A new bookmark ([`PdfEditor::add_outline_item`], 4f.2), Python's keyword arguments; `Default`
/// is Python's defaults (no target, open).
#[derive(Clone, Debug, PartialEq)]
pub struct OutlineItem {
    pub title: String,
    /// 1-based; opened fitted, or at `left`/`top`/`zoom`. Not with `url`.
    pub page_no: Option<i32>,
    pub url: Option<String>,
    /// A position needs `page_no`; a `None` one keeps the viewer's.
    pub left: Option<f64>,
    pub top: Option<f64>,
    pub zoom: Option<f64>,
    /// r, g, b in 0..=1; `None`: the viewer's.
    pub color: Option<[f64; 3]>,
    pub bold: bool,
    pub italic: bool,
    /// `false` shows its children folded.
    pub is_open: bool,
}

impl Default for OutlineItem {
    fn default() -> Self {
        OutlineItem {
            title: String::new(),
            page_no: None,
            url: None,
            left: None,
            top: None,
            zoom: None,
            color: None,
            bold: false,
            italic: false,
            is_open: true,
        }
    }
}

/// [`PdfEditor::update_outline_item`]'s changes (4f.2): the outer `None` is "not given" (Python's
/// default), `Some(None)` Python's `None`; only what is given changes. A page or url given
/// replaces the target (both `Some(None)`: no target). `Default`: nothing given.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct OutlineChanges {
    pub title: Option<String>,
    pub page_no: Option<Option<i32>>,
    pub url: Option<Option<String>>,
    pub left: Option<Option<f64>>,
    pub top: Option<Option<f64>>,
    pub zoom: Option<Option<f64>>,
    pub color: Option<Option<[f64; 3]>>,
    pub bold: Option<bool>,
    pub italic: Option<bool>,
    pub is_open: Option<bool>,
}

/// [`PdfEditor::update_form_field`]'s changes (4f.2): `None` is "not given"; `tooltip:
/// Some(None)` removes the tooltip. `Default`: nothing given.
///
/// Provisional: may change after the ABI freeze (spec §1.6).
#[derive(Clone, Debug, Default, PartialEq)]
pub struct FieldChanges {
    /// Renames the field's last name part.
    pub new_name: Option<String>,
    /// Moves or resizes a field with one widget.
    pub rect: Option<Rect>,
    pub read_only: Option<bool>,
    pub required: Option<bool>,
    pub tooltip: Option<Option<String>>,
    /// Replaces a choice field's options.
    pub options: Option<Vec<String>>,
}

// The editor's value sets (Q84): the C numbers (`docling_pdf.h`), as C++'s enums.

/// A page box of [`PdfEditor::set_page_box`].
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
#[non_exhaustive]
#[repr(i32)]
pub enum PageBox {
    Media = sys::DPDF_BOX_MEDIA,
    Crop = sys::DPDF_BOX_CROP,
    Bleed = sys::DPDF_BOX_BLEED,
    Trim = sys::DPDF_BOX_TRIM,
    Art = sys::DPDF_BOX_ART,
}

/// The catalog's `/PageLayout` ([`PdfEditor::set_page_layout`]).
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
#[non_exhaustive]
#[repr(i32)]
pub enum PageLayout {
    SinglePage = sys::DPDF_PAGE_LAYOUT_SINGLE_PAGE,
    OneColumn = sys::DPDF_PAGE_LAYOUT_ONE_COLUMN,
    TwoColumnLeft = sys::DPDF_PAGE_LAYOUT_TWO_COLUMN_LEFT,
    TwoColumnRight = sys::DPDF_PAGE_LAYOUT_TWO_COLUMN_RIGHT,
    TwoPageLeft = sys::DPDF_PAGE_LAYOUT_TWO_PAGE_LEFT,
    TwoPageRight = sys::DPDF_PAGE_LAYOUT_TWO_PAGE_RIGHT,
}

/// The catalog's `/PageMode` ([`PdfEditor::set_page_mode`]).
///
/// Provisional: may change after the ABI freeze (spec §1.6).
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
#[non_exhaustive]
#[repr(i32)]
pub enum PageMode {
    UseNone = sys::DPDF_PAGE_MODE_USE_NONE,
    UseOutlines = sys::DPDF_PAGE_MODE_USE_OUTLINES,
    UseThumbs = sys::DPDF_PAGE_MODE_USE_THUMBS,
    FullScreen = sys::DPDF_PAGE_MODE_FULL_SCREEN,
    UseOc = sys::DPDF_PAGE_MODE_USE_OC,
    UseAttachments = sys::DPDF_PAGE_MODE_USE_ATTACHMENTS,
}

/// A page label's numbering, `/S` `/D`, `/R`, `/r`, `/A`, `/a` ([`PdfEditor::set_page_label`]).
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
#[non_exhaustive]
#[repr(i32)]
pub enum PageLabelStyle {
    Decimal = sys::DPDF_LABEL_STYLE_DECIMAL,
    RomanUpper = sys::DPDF_LABEL_STYLE_ROMAN_UPPER,
    RomanLower = sys::DPDF_LABEL_STYLE_ROMAN_LOWER,
    AlphaUpper = sys::DPDF_LABEL_STYLE_ALPHA_UPPER,
    AlphaLower = sys::DPDF_LABEL_STYLE_ALPHA_LOWER,
}

/// [`PdfEditor::set_output_options`]'s object streams.
///
/// Provisional: may change after the ABI freeze (spec §1.6).
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
#[non_exhaustive]
#[repr(i32)]
pub enum ObjectStreams {
    Preserve = sys::DPDF_OBJECT_STREAMS_PRESERVE,
    Generate = sys::DPDF_OBJECT_STREAMS_GENERATE,
    Disable = sys::DPDF_OBJECT_STREAMS_DISABLE,
}

/// A named page size ([`PageSize::Name`]).
///
/// Provisional: may change after the ABI freeze (spec §1.6).
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
#[non_exhaustive]
#[repr(i32)]
pub enum PageSizeName {
    /// 841.89 x 1190.55
    A3 = sys::DPDF_PAGE_SIZE_A3,
    /// 595.28 x 841.89
    A4 = sys::DPDF_PAGE_SIZE_A4,
    /// 419.53 x 595.28
    A5 = sys::DPDF_PAGE_SIZE_A5,
    /// 612 x 792
    Letter = sys::DPDF_PAGE_SIZE_LETTER,
    /// 612 x 1008
    Legal = sys::DPDF_PAGE_SIZE_LEGAL,
}

/// A [`Picture`]'s samples: 1, 3 or 4 components.
///
/// Provisional: may change after the ABI freeze (spec §1.6).
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
#[non_exhaustive]
#[repr(i32)]
pub enum Colorspace {
    Gray = sys::DPDF_COLORSPACE_GRAY,
    Rgb = sys::DPDF_COLORSPACE_RGB,
    Cmyk = sys::DPDF_COLORSPACE_CMYK,
}

/// One of the 12 standard fonts the editor writes Latin text in ([`PdfEditor::draw_text`],
/// [`PdfEditor::add_table_of_contents`]).
///
/// Provisional: may change after the ABI freeze (spec §1.6).
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
#[non_exhaustive]
#[repr(i32)]
pub enum StandardFont {
    Helvetica = sys::DPDF_FONT_HELVETICA,
    HelveticaBold = sys::DPDF_FONT_HELVETICA_BOLD,
    HelveticaOblique = sys::DPDF_FONT_HELVETICA_OBLIQUE,
    HelveticaBoldOblique = sys::DPDF_FONT_HELVETICA_BOLD_OBLIQUE,
    TimesRoman = sys::DPDF_FONT_TIMES_ROMAN,
    TimesBold = sys::DPDF_FONT_TIMES_BOLD,
    TimesItalic = sys::DPDF_FONT_TIMES_ITALIC,
    TimesBoldItalic = sys::DPDF_FONT_TIMES_BOLD_ITALIC,
    Courier = sys::DPDF_FONT_COURIER,
    CourierBold = sys::DPDF_FONT_COURIER_BOLD,
    CourierOblique = sys::DPDF_FONT_COURIER_OBLIQUE,
    CourierBoldOblique = sys::DPDF_FONT_COURIER_BOLD_OBLIQUE,
}

/// A page size (4f.2): a name or a width and height in points.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum PageSize {
    Name(PageSizeName),
    Points(f64, f64),
}

/// An image prepared for a page ([`PdfEditor::add_images`], Python's `_pdf_images.Picture`; no
/// decoding here), borrowing its samples (no copy). `Default`: an empty RGB picture.
///
/// Provisional: may change after the ABI freeze (spec §1.6).
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Picture<'a> {
    pub width: i32,
    pub height: i32,
    pub colorspace: Colorspace,
    /// A JPEG file (`is_jpeg`) or `width` x `height` x components samples.
    pub data: &'a [u8],
    pub is_jpeg: bool,
    /// Samples stored inverted (Adobe CMYK JPEG).
    pub invert: bool,
    /// `width` x `height` opacity samples.
    pub alpha: Option<&'a [u8]>,
    /// x and y resolution; `None` (or not finite and positive): 72.
    pub dpi: Option<[f64; 2]>,
    /// The clockwise page rotation that shows it upright.
    pub rotate: i32,
}

impl Default for Picture<'_> {
    fn default() -> Self {
        Picture {
            width: 0,
            height: 0,
            colorspace: Colorspace::Rgb,
            data: &[],
            is_jpeg: false,
            invert: false,
            alpha: None,
            dpi: None,
            rotate: 0,
        }
    }
}

/// One fallible C call on a handle: `sys::$f(handle, args…, err)`.
macro_rules! c_call {
    ($handle:expr, $f:ident($($arg:expr),* $(,)?)) => {
        call(|err| {
            // SAFETY: `$handle` is a live handle that the caller's wrapper retains for the call;
            // every pointer argument points into a value this function owns or borrows for the
            // whole call (a CString, a slice, an array, an out-variable), as the C call requires.
            unsafe { sys::$f($handle, $($arg,)* err) }
        })
    };
}

/// A `Some` string as a C string.
fn c_opt(s: Option<&str>) -> Result<Option<CString>> {
    s.map(c_string).transpose()
}

/// NULL for `None` (an `_or_null` argument).
fn opt_ptr(s: &Option<CString>) -> *const c_char {
    s.as_ref().map_or(ptr::null(), |s| s.as_ptr())
}

fn c_strings(items: &[&str]) -> Result<Vec<CString>> {
    items.iter().map(|s| c_string(s)).collect()
}

/// JSON text owned by the caller (`dpdf_text_release`), as a `String`.
fn json(
    f: impl FnOnce(*mut *mut c_char, *mut *mut sys::dpdf_error_t) -> sys::dpdf_status,
) -> Result<String> {
    let mut text = ptr::null_mut();
    call(|err| f(&mut text, err))?;
    // SAFETY: on success the library returns a NUL-terminated UTF-8 text the caller owns.
    let copy = unsafe { CStr::from_ptr(text) }
        .to_string_lossy()
        .into_owned();
    // SAFETY: the text `call` returned, released once, after the copy.
    unsafe { sys::dpdf_text_release(text) };
    Ok(copy)
}

/// A C string array's pointers (the strings stay owned by `items`).
fn ptrs(items: &[CString]) -> Vec<*const c_char> {
    items.iter().map(|s| s.as_ptr()).collect()
}

/// A `PageSize` as C's name number or dimensions (`None` when not given).
fn page_size_args(page_size: Option<PageSize>) -> (sys::dpdf_page_size_name, Option<[f64; 2]>) {
    match page_size {
        None => (sys::DPDF_PAGE_SIZE_NONE, None),
        Some(PageSize::Name(name)) => (name as i32, None),
        Some(PageSize::Points(w, h)) => (sys::DPDF_PAGE_SIZE_NONE, Some([w, h])),
    }
}

/// An optional value as an `_or_null` pointer into it.
fn opt_ref<T>(v: &Option<T>) -> *const T {
    v.as_ref().map_or(ptr::null(), |v| v)
}

/// The array of `count` views a call returned: each view's reference moves into a
/// `PdfEditorPage`, then the array alone is released (count 0), as C++.
///
/// # Safety
/// `views` and `count` come from a successful call that returns a views array the caller owns.
unsafe fn take_views(
    views: *mut *mut sys::dpdf_page_view_t,
    count: usize,
) -> Result<Vec<PdfEditorPage>> {
    let pages = (0..count)
        .map(|i| Handle::adopt(*views.add(i)).map(PdfEditorPage))
        .collect();
    sys::dpdf_page_views_release(views, 0);
    pages
}

/// A page number that may be absent: `None` is C's 0, an explicit 0 is out of range (as Python).
fn absent(page_no: Option<i32>) -> Result<i32> {
    match page_no {
        Some(0) => Err(Error::new(
            ErrorKind::InvalidArgument,
            "page number 0 out of range; pages start at 1",
        )),
        p => Ok(p.unwrap_or(0)),
    }
}

/// One PDF opened to read and edit it (spec §11), today's Python `PdfEditor` names (L99 Q22);
/// page numbers are 1-based and resolved at the call. Not `Clone` (C++ is move-only);
/// `Send + Sync`: every call, edits included, takes `&self` and is serialised by the editor's own
/// lock, so threads may share one editor (`Arc<PdfEditor>`). A page, info, source or view it
/// returned stays valid after it is dropped.
pub struct PdfEditor(Handle<sys::dpdf_editor_t>);

// SAFETY: the C editor serialises every call under its own lock, from any thread (spec §1.4, b3;
// 4e.1's TSan case), and its last release may come from any thread (refcounted, §1.2).
unsafe impl Send for PdfEditor {}
unsafe impl Sync for PdfEditor {}

/// A view of an editor's page (Python's `PdfEditorPage`), from [`PdfEditor::get_page`]. It retains
/// the editor; every read is live and decodes nothing. Once the editor's page list changes (a page
/// removed or moved, one inserted before the last), every read is `StaleHandle`. Clone = retain.
#[derive(Clone)]
pub struct PdfEditorPage(Handle<sys::dpdf_page_view_t>);

// SAFETY: a view holds fixed values (its editor's reference, a page index, a generation); each read
// takes its editor's lock (spec §11, 4e.2b), and the last release may come from any thread.
unsafe impl Send for PdfEditorPage {}
unsafe impl Sync for PdfEditorPage {}

impl PdfEditorPage {
    fn ptr(&self) -> *mut sys::dpdf_page_view_t {
        self.0.as_ptr()
    }

    /// Its 1-based number now.
    pub fn page_no(&self) -> Result<i32> {
        let mut n = 0;
        c_call!(self.ptr(), dpdf_page_view_page_no(&mut n))?;
        Ok(n)
    }

    fn page_box(&self, which: i32) -> Result<Rect> {
        let mut b = [0.0; 4];
        c_call!(self.ptr(), dpdf_page_view_box(which, b.as_mut_ptr()))?;
        Ok(Rect {
            x0: b[0],
            y0: b[1],
            x1: b[2],
            y1: b[3],
        })
    }

    /// The box as PDF resolves it (inherited, defaulted), in PDF user space: left, bottom, right, top.
    pub fn mediabox(&self) -> Result<Rect> {
        self.page_box(sys::DPDF_BOX_MEDIA)
    }

    pub fn cropbox(&self) -> Result<Rect> {
        self.page_box(sys::DPDF_BOX_CROP)
    }

    pub fn bleedbox(&self) -> Result<Rect> {
        self.page_box(sys::DPDF_BOX_BLEED)
    }

    pub fn trimbox(&self) -> Result<Rect> {
        self.page_box(sys::DPDF_BOX_TRIM)
    }

    pub fn artbox(&self) -> Result<Rect> {
        self.page_box(sys::DPDF_BOX_ART)
    }

    /// Clockwise `/Rotate`: 0, 90, 180 or 270.
    pub fn rotation(&self) -> Result<i32> {
        let mut r = 0;
        c_call!(self.ptr(), dpdf_page_view_rotation(&mut r))?;
        Ok(r)
    }

    /// `/UserUnit`, 1 when absent.
    pub fn user_unit(&self) -> Result<f64> {
        let mut u = 0.0;
        c_call!(self.ptr(), dpdf_page_view_user_unit(&mut u))?;
        Ok(u)
    }

    /// JSON text: one object per annotation keyed by PDF name; `"index"` is its position in
    /// `/Annots`; a link into the document has `"page"` (1-based).
    pub fn annotations(&self) -> Result<String> {
        json(|text, err| {
            // SAFETY: a live view; `text` and `err` are out-variables of `json`.
            unsafe { sys::dpdf_page_view_annotations(self.ptr(), text, err) }
        })
    }

    /// The page's annotation table, read now: the rows of [`Page::annotations`] on the same
    /// file, without the page-frame `x0` … `y1`.
    pub fn annotation_table(&self) -> Result<PdfEditorAnnotationTable> {
        Handle::create(|out, err| unsafe {
            sys::dpdf_page_view_annotation_table(self.ptr(), out, err)
        })
        .map(PdfEditorAnnotationTable)
    }
}

table! {
    /// [`PdfEditorPage::annotation_table`]: one row per dictionary of the page's `/Annots`, `index`
    /// its position, `rect_*` the `/Rect` in PDF user space as stored (NaN where missing or not a
    /// number).
    PdfEditorAnnotationTable {
        index: Column<i32>, subtype: TextColumn,
        rect_x0: Column<f64>, rect_y0: Column<f64>, rect_x1: Column<f64>, rect_y1: Column<f64>,
    }
}

impl PdfEditor {
    /// An empty document (no pages; Python's `PdfEditor()`). `strict` and `read_only` belong to
    /// an opened file: `InvalidArgument`.
    pub fn new(options: EditorOptions) -> Result<PdfEditor> {
        require_abi()?;
        if options.strict || options.read_only {
            return Err(Error::new(
                ErrorKind::InvalidArgument,
                "an empty document is neither strict nor read-only",
            ));
        }
        Handle::create(|out, err| {
            // SAFETY: `out` and `err` are out-variables of `Handle::create`.
            unsafe { sys::dpdf_editor_create_empty(options.flags(), out, err) }
        })
        .map(PdfEditor)
    }

    /// Opens `source` (its bytes are shared, not copied); load errors as [`Parser::load`](crate::Parser::load).
    pub fn open(source: &Source, options: EditorOptions) -> Result<PdfEditor> {
        require_abi()?;
        Handle::create(|out, err| {
            // SAFETY: `source` retains its handle for the call; `out` and `err` are out-variables.
            unsafe { sys::dpdf_editor_open(source.0.as_ptr(), options.flags(), out, err) }
        })
        .map(PdfEditor)
        .map_err(|e| source.load_error(e))
    }

    fn ptr(&self) -> *mut sys::dpdf_editor_t {
        self.0.as_ptr()
    }

    pub fn page_count(&self) -> Result<i32> {
        let mut n = 0;
        c_call!(self.ptr(), dpdf_editor_page_count(&mut n))?;
        Ok(n)
    }

    /// True once the editor works on its own copy (also after a refused first edit, B43).
    pub fn is_modified(&self) -> bool {
        let mut modified = false;
        // SAFETY: a live editor and an out-variable; it cannot fail on them.
        unsafe { sys::dpdf_editor_is_modified(self.ptr(), &mut modified) };
        modified
    }

    /// Page `page_no` (1-based) decoded now, under the editor's lock, with `options` (an eager
    /// render is `InvalidArgument`); the page holds nothing of the editor.
    pub fn page(&self, page_no: i32, options: DecodeOptions) -> Result<Page> {
        let carrier = PageRequest::all(DocumentId(0)).options(options).to_c()?; // b4: options only
        Handle::create(|out, err| {
            // SAFETY: a live editor; `carrier` lives across the call; out-variables.
            unsafe { sys::dpdf_editor_page(self.ptr(), page_no, carrier.0, out, err) }
        })
        .map(Page)
    }

    /// The current document's snapshot (spec §5.1); an edited one reports the output encryption. Its
    /// destination points are in the page frame on the crop box (L202, Q73); the editor's other rects
    /// and points are in PDF user space.
    pub fn info(&self) -> Result<DocumentInfo> {
        Handle::create(|out, err| {
            // SAFETY: a live editor; out-variables.
            unsafe { sys::dpdf_editor_info(self.ptr(), out, err) }
        })
        .map(DocumentInfo)
    }

    /// The interchange value: the opened source while unmodified, else the written current state
    /// (shared, not copied), with the password that opens it (the output user password, 4f.1,
    /// L204 (5)); it loads as it is.
    pub fn source(&self) -> Result<Source> {
        Handle::create(|out, err| {
            // SAFETY: a live editor; out-variables.
            unsafe { sys::dpdf_editor_source(self.ptr(), out, err) }
        })
        .map(Source)
    }

    /// The current state written as one complete PDF (a rewrite; encrypted as
    /// [`encrypt`](Self::encrypt) set): the serialization, bytes only (L204 (5)), borrowed from the
    /// library's buffer (no copy). An encrypted one loads with its password, or from
    /// [`source`](Self::source).
    pub fn to_bytes(&self) -> Result<Bytes> {
        Handle::create(|out, err| {
            // SAFETY: a live editor; out-variables.
            unsafe { sys::dpdf_editor_to_bytes(self.ptr(), out, err) }
        })
        .map(|h| Bytes(Source(h)))
    }

    /// An edit.
    ///
    /// Provisional: may change after the ABI freeze (spec §1.6).
    pub fn set_output_options(
        &self,
        compress_streams: bool,
        object_streams: ObjectStreams,
        linearize: bool,
    ) -> Result<()> {
        c_call!(
            self.ptr(),
            dpdf_editor_set_output_options(compress_streams, object_streams as i32, linearize)
        )
    }

    /// A bounded JSON view (depth 1..=32) of object `object_id` (>= 1).
    ///
    /// Provisional: may change after the ABI freeze (spec §1.6).
    pub fn get_object(&self, object_id: i32, depth: i32) -> Result<String> {
        json(|text, err| {
            // SAFETY: a live editor; out-variables of `json`.
            unsafe { sys::dpdf_editor_get_object(self.ptr(), object_id, depth, text, err) }
        })
    }

    /// The trailer as JSON text (Python's depth: 2).
    ///
    /// Provisional: may change after the ABI freeze (spec §1.6).
    pub fn trailer(&self, depth: i32) -> Result<String> {
        json(|text, err| {
            // SAFETY: a live editor; out-variables of `json`.
            unsafe { sys::dpdf_editor_trailer(self.ptr(), depth, text, err) }
        })
    }

    /// The catalog as JSON text (Python's depth: 3).
    ///
    /// Provisional: may change after the ABI freeze (spec §1.6).
    pub fn root_object(&self, depth: i32) -> Result<String> {
        json(|text, err| {
            // SAFETY: a live editor; out-variables of `json`.
            unsafe { sys::dpdf_editor_root_object(self.ptr(), depth, text, err) }
        })
    }

    // ---- page edits (4e.2a): page numbers 1-based, resolved at the call ----

    /// Python's defaults: `clean` false, `detach_references` true.
    pub fn remove_page(&self, page_no: i32, clean: bool, detach_references: bool) -> Result<()> {
        c_call!(
            self.ptr(),
            dpdf_editor_remove_page(page_no, clean, detach_references)
        )
    }

    /// `to_page_no`: the page's position afterwards.
    ///
    /// Provisional: may change after the ABI freeze (spec §1.6).
    pub fn move_page(&self, page_no: i32, to_page_no: i32) -> Result<()> {
        c_call!(self.ptr(), dpdf_editor_move_page(page_no, to_page_no))
    }

    /// Clockwise, a multiple of 90, added to the page's rotation.
    pub fn rotate_page(&self, page_no: i32, angle: i32) -> Result<()> {
        c_call!(self.ptr(), dpdf_editor_rotate_page(page_no, angle))
    }

    pub fn set_page_rotation(&self, page_no: i32, angle: i32) -> Result<()> {
        c_call!(self.ptr(), dpdf_editor_set_page_rotation(page_no, angle))
    }

    pub fn set_page_box(&self, page_no: i32, page_box: PageBox, bounds: Rect) -> Result<()> {
        let b = page_box as i32;
        c_call!(
            self.ptr(),
            dpdf_editor_set_page_box(page_no, b, bounds.x0, bounds.y0, bounds.x1, bounds.y1)
        )
    }

    pub fn scale_page(&self, page_no: i32, sx: f64, sy: f64) -> Result<()> {
        c_call!(self.ptr(), dpdf_editor_scale_page(page_no, sx, sy))
    }

    /// Scales the page so that its media box gets this size in points.
    ///
    /// Provisional: may change after the ABI freeze (spec §1.6).
    pub fn scale_page_to(&self, page_no: i32, width: f64, height: f64) -> Result<()> {
        c_call!(
            self.ptr(),
            dpdf_editor_scale_page_to(page_no, width, height)
        )
    }

    /// `ctm`: `a b c d e f`, applied to the content and annotations (the boxes stay).
    pub fn transform_page(&self, page_no: i32, ctm: [f64; 6]) -> Result<()> {
        c_call!(
            self.ptr(),
            dpdf_editor_transform_page(page_no, ctm.as_ptr())
        )
    }

    pub fn transfer_page_rotation_to_content(&self, page_no: i32) -> Result<()> {
        c_call!(
            self.ptr(),
            dpdf_editor_transfer_page_rotation_to_content(page_no)
        )
    }

    fn new_page(
        &self,
        f: impl FnOnce(*mut *mut sys::dpdf_page_view_t, *mut *mut sys::dpdf_error_t) -> sys::dpdf_status,
    ) -> Result<PdfEditorPage> {
        Handle::create(f).map(PdfEditorPage)
    }

    /// A copy before `before_page_no` (`None`: after the last page, under the lock); a view of it.
    ///
    /// Provisional: may change after the ABI freeze (spec §1.6).
    pub fn duplicate_page(
        &self,
        page_no: i32,
        before_page_no: Option<i32>,
    ) -> Result<PdfEditorPage> {
        let before = absent(before_page_no)?;
        self.new_page(|out, err| {
            // SAFETY: a live editor; out-variables.
            unsafe { sys::dpdf_editor_duplicate_page(self.ptr(), page_no, before, out, err) }
        })
    }

    pub fn insert_blank_page(
        &self,
        before_page_no: i32,
        width: f64,
        height: f64,
    ) -> Result<PdfEditorPage> {
        self.new_page(|out, err| {
            // SAFETY: a live editor; out-variables.
            unsafe {
                sys::dpdf_editor_insert_blank_page(
                    self.ptr(),
                    before_page_no,
                    width,
                    height,
                    out,
                    err,
                )
            }
        })
    }

    /// A copy of a page of this or another editor (a stale view is `StaleHandle`); a view of it.
    pub fn insert_page(&self, page: &PdfEditorPage, before_page_no: i32) -> Result<PdfEditorPage> {
        self.new_page(|out, err| {
            // SAFETY: a live editor and a live view (`page` retains it); out-variables.
            unsafe {
                sys::dpdf_editor_insert_page(self.ptr(), page.ptr(), before_page_no, out, err)
            }
        })
    }

    /// As [`insert_page`](Self::insert_page), after the last page (resolved under the lock).
    pub fn add_page(&self, page: &PdfEditorPage) -> Result<PdfEditorPage> {
        self.new_page(|out, err| {
            // SAFETY: a live editor and a live view; out-variables.
            unsafe { sys::dpdf_editor_add_page(self.ptr(), page.ptr(), out, err) }
        })
    }

    /// Latin text in a standard font, baseline at (x, y); `color` r, g, b in 0..=1. Python's
    /// defaults: `size` 12, `font` `Helvetica`, black.
    ///
    /// Provisional: may change after the ABI freeze (spec §1.6).
    #[allow(clippy::too_many_arguments)] // Python's parameters
    pub fn draw_text(
        &self,
        page_no: i32,
        text: &str,
        x: f64,
        y: f64,
        size: f64,
        font: StandardFont,
        color: [f64; 3],
    ) -> Result<()> {
        let text = c_string(text)?;
        c_call!(
            self.ptr(),
            dpdf_editor_draw_text(
                page_no,
                text.as_ptr(),
                x,
                y,
                size,
                font as i32,
                color[0],
                color[1],
                color[2]
            )
        )
    }

    /// Copies pages of `source` (its own password; a text one prepared as on the open) into this
    /// document; the source's load error
    /// as [`Parser::load`](crate::Parser::load)'s.
    pub fn append(&self, source: &Source, options: &AppendOptions) -> Result<()> {
        let before = absent(options.before_page_no)?;
        let item = c_opt(options.outline_item.as_deref())?;
        // an empty selection is not NULL (every page): an empty Vec's pointer is never NULL
        let (selection, count) = options
            .page_nos
            .as_ref()
            .map_or((ptr::null(), 0), |p| (p.as_ptr(), p.len()));
        c_call!(
            self.ptr(),
            dpdf_editor_append(
                source.0.as_ptr(),
                selection,
                count,
                before,
                options.import_outline,
                opt_ptr(&item)
            )
        )
        .map_err(|e| source.load_error(e))
    }

    /// Draws the page of `source_page` (a view of this or another editor) on page `page_no`.
    pub fn overlay_page(
        &self,
        page_no: i32,
        source_page: &PdfEditorPage,
        options: &OverlayOptions,
    ) -> Result<()> {
        let ctm = options.ctm.as_ref().map_or(ptr::null(), |m| m.as_ptr());
        let flags = [
            (!options.over, sys::DPDF_OVERLAY_UNDER),
            (options.fit, sys::DPDF_OVERLAY_FIT),
            (options.crop, sys::DPDF_OVERLAY_CROP),
            (options.expand, sys::DPDF_OVERLAY_EXPAND),
        ]
        .iter()
        .filter(|(on, _)| *on)
        .fold(0, |flags, (_, bit)| flags | *bit as u32);
        c_call!(
            self.ptr(),
            dpdf_editor_overlay_page(page_no, source_page.ptr(), flags, ctm)
        )
    }

    // ---- document edits, forms, annotations, attachments, scripts (4e.2b) ----

    /// `/Info` entries (`"Title"` or `"/Title"`); a `None` value removes the entry.
    pub fn add_metadata(&self, infos: &[(&str, Option<&str>)]) -> Result<()> {
        let keys = c_strings(&infos.iter().map(|(k, _)| *k).collect::<Vec<_>>())?;
        let values = infos
            .iter()
            .map(|(_, v)| c_opt(*v))
            .collect::<Result<Vec<_>>>()?;
        let key_ptrs: Vec<_> = keys.iter().map(|k| k.as_ptr()).collect();
        let value_ptrs: Vec<_> = values.iter().map(opt_ptr).collect();
        c_call!(
            self.ptr(),
            dpdf_editor_add_metadata(key_ptrs.as_ptr(), value_ptrs.as_ptr(), key_ptrs.len())
        )
    }

    /// The XMP packet's bytes; `None` removes the `/Metadata` stream.
    ///
    /// Provisional: may change after the ABI freeze (spec §1.6).
    pub fn set_xmp_metadata(&self, packet: Option<&[u8]>) -> Result<()> {
        // an empty packet is not NULL (remove): an empty slice's pointer is never NULL
        let (data, size) = packet.map_or((ptr::null(), 0), |p| (p.as_ptr(), p.len()));
        c_call!(self.ptr(), dpdf_editor_set_xmp_metadata(data, size))
    }

    /// `None` removes the entry.
    pub fn set_page_layout(&self, layout: Option<PageLayout>) -> Result<()> {
        let layout = layout.map_or(sys::DPDF_PAGE_LAYOUT_NONE, |l| l as i32);
        c_call!(self.ptr(), dpdf_editor_set_page_layout(layout))
    }

    /// `None` removes the entry.
    ///
    /// Provisional: may change after the ABI freeze (spec §1.6).
    pub fn set_page_mode(&self, mode: Option<PageMode>) -> Result<()> {
        let mode = mode.map_or(sys::DPDF_PAGE_MODE_NONE, |m| m as i32);
        c_call!(self.ptr(), dpdf_editor_set_page_mode(mode))
    }

    /// Opens the document at the page, fitted; `None` removes the open action.
    ///
    /// Provisional: may change after the ABI freeze (spec §1.6).
    pub fn set_open_destination(&self, page_no: Option<i32>) -> Result<()> {
        let page_no = absent(page_no)?;
        c_call!(self.ptr(), dpdf_editor_set_open_destination(page_no))
    }

    /// `style` `None`: the prefix alone; `start` `None` is 1.
    pub fn set_page_label(
        &self,
        first_page_no: i32,
        last_page_no: i32,
        style: Option<PageLabelStyle>,
        prefix: Option<&str>,
        start: Option<i32>,
    ) -> Result<()> {
        let style = style.map_or(sys::DPDF_LABEL_STYLE_NONE, |s| s as i32);
        let prefix = c_opt(prefix)?;
        c_call!(
            self.ptr(),
            dpdf_editor_set_page_label(
                first_page_no,
                last_page_no,
                style,
                opt_ptr(&prefix),
                start.unwrap_or(1)
            )
        )
    }

    pub fn add_named_destination(&self, title: &str, page_no: i32) -> Result<()> {
        let title = c_string(title)?;
        c_call!(
            self.ptr(),
            dpdf_editor_add_named_destination(title.as_ptr(), page_no)
        )
    }

    /// `item_id`: the [`OutlineTable`](crate::OutlineTable)'s `object`.
    ///
    /// Provisional: may change after the ABI freeze (spec §1.6).
    pub fn remove_outline_item(&self, item_id: i32) -> Result<()> {
        c_call!(self.ptr(), dpdf_editor_remove_outline_item(item_id))
    }

    /// Under `parent` (`None`: the top level) at the 0-based `index` among its new siblings
    /// (`None`: last), with its children.
    pub fn move_outline_item(
        &self,
        item_id: i32,
        parent: Option<i32>,
        index: Option<i32>,
    ) -> Result<()> {
        c_call!(
            self.ptr(),
            dpdf_editor_move_outline_item(item_id, parent.unwrap_or(0), index.unwrap_or(-1))
        )
    }

    /// Provisional: may change after the ABI freeze (spec §1.6).
    pub fn clear_outline(&self) -> Result<()> {
        c_call!(self.ptr(), dpdf_editor_clear_outline())
    }

    /// Field names and values (a checkbox takes `"true"`, `"false"` or a state); returns the
    /// number of fields set.
    ///
    /// Provisional: may change after the ABI freeze (spec §1.6).
    pub fn update_form_field_values(&self, fields: &[(&str, &str)], flatten: bool) -> Result<i32> {
        let names = c_strings(&fields.iter().map(|(n, _)| *n).collect::<Vec<_>>())?;
        let values = c_strings(&fields.iter().map(|(_, v)| *v).collect::<Vec<_>>())?;
        let name_ptrs: Vec<_> = names.iter().map(|n| n.as_ptr()).collect();
        let value_ptrs: Vec<_> = values.iter().map(|v| v.as_ptr()).collect();
        let mut updated = 0;
        c_call!(
            self.ptr(),
            dpdf_editor_update_form_field_values(
                name_ptrs.as_ptr(),
                value_ptrs.as_ptr(),
                name_ptrs.len(),
                flatten,
                &mut updated
            )
        )?;
        Ok(updated)
    }

    pub fn set_need_appearances_writer(&self, state: bool) -> Result<()> {
        c_call!(self.ptr(), dpdf_editor_set_need_appearances_writer(state))
    }

    /// Paints every visible annotation, form widgets included, into its page and removes it.
    ///
    /// Provisional: may change after the ABI freeze (spec §1.6).
    pub fn flatten_annotations(&self) -> Result<()> {
        c_call!(self.ptr(), dpdf_editor_flatten_annotations())
    }

    /// Provisional: may change after the ABI freeze (spec §1.6).
    pub fn remove_form_field(&self, name: &str) -> Result<()> {
        let name = c_string(name)?;
        c_call!(self.ptr(), dpdf_editor_remove_form_field(name.as_ptr()))
    }

    /// A link over `rect` on `page_no` to page `target_page_no` of this document.
    ///
    /// Provisional: may change after the ABI freeze (spec §1.6).
    pub fn add_link(&self, page_no: i32, rect: Rect, target_page_no: i32) -> Result<()> {
        let r = [rect.x0, rect.y0, rect.x1, rect.y1];
        c_call!(
            self.ptr(),
            dpdf_editor_add_link(page_no, r.as_ptr(), target_page_no)
        )
    }

    /// From every page, the annotations of these subtypes (`"/Link"` or `"Link"`); empty: all
    /// but form widgets. Returns the number removed.
    pub fn remove_annotations(&self, subtypes: &[&str]) -> Result<i32> {
        let names = c_strings(subtypes)?;
        let ptrs: Vec<_> = names.iter().map(|n| n.as_ptr()).collect();
        let list = if ptrs.is_empty() {
            ptr::null()
        } else {
            ptrs.as_ptr()
        };
        let mut removed = 0;
        c_call!(
            self.ptr(),
            dpdf_editor_remove_annotations(list, ptrs.len(), &mut removed)
        )?;
        Ok(removed)
    }

    /// Embeds `data` under `filename`, replacing one of that name.
    pub fn add_attachment(
        &self,
        filename: &str,
        data: &[u8],
        description: Option<&str>,
        mime_type: Option<&str>,
    ) -> Result<()> {
        let filename = c_string(filename)?;
        let (description, mime_type) = (c_opt(description)?, c_opt(mime_type)?);
        c_call!(
            self.ptr(),
            dpdf_editor_add_attachment(
                filename.as_ptr(),
                data.as_ptr(),
                data.len(),
                opt_ptr(&description),
                opt_ptr(&mime_type)
            )
        )
    }

    /// `false` when there was none.
    ///
    /// Provisional: may change after the ABI freeze (spec §1.6).
    pub fn remove_attachment(&self, name: &str) -> Result<bool> {
        let name = c_string(name)?;
        let mut removed = false;
        c_call!(
            self.ptr(),
            dpdf_editor_remove_attachment(name.as_ptr(), &mut removed)
        )?;
        Ok(removed)
    }

    /// The attachment's content, a copy (as C++).
    pub fn get_attachment(&self, name: &str) -> Result<Vec<u8>> {
        let name = c_string(name)?;
        let (mut data, mut size) = (ptr::null_mut(), 0);
        c_call!(
            self.ptr(),
            dpdf_editor_get_attachment(name.as_ptr(), &mut data, &mut size)
        )?;
        let copy = if size == 0 {
            Vec::new()
        } else {
            // SAFETY: on success `data` holds `size` bytes the caller owns until the release below.
            unsafe { std::slice::from_raw_parts(data, size) }.to_vec()
        };
        // SAFETY: released once; NULL is allowed.
        unsafe { sys::dpdf_bytes_release(data) };
        Ok(copy)
    }

    /// A document-level script (stored, never run).
    pub fn add_js(&self, javascript: &str, name: Option<&str>) -> Result<()> {
        let (javascript, name) = (c_string(javascript)?, c_opt(name)?);
        c_call!(
            self.ptr(),
            dpdf_editor_add_js(javascript.as_ptr(), opt_ptr(&name))
        )
    }

    /// Returns the number of scripts and scripted actions removed.
    ///
    /// Provisional: may change after the ABI freeze (spec §1.6).
    pub fn remove_javascript(&self) -> Result<i32> {
        let mut removed = 0;
        c_call!(self.ptr(), dpdf_editor_remove_javascript(&mut removed))?;
        Ok(removed)
    }

    // ---- reads (4e.2b) ----

    /// JSON text: the form fields by fully qualified name, `"pages"` 1-based.
    pub fn get_fields(&self) -> Result<String> {
        json(|text, err| {
            // SAFETY: a live editor; out-variables of `json`.
            unsafe { sys::dpdf_editor_get_fields(self.ptr(), text, err) }
        })
    }

    pub fn has_form(&self) -> Result<bool> {
        let mut has = false;
        c_call!(self.ptr(), dpdf_editor_has_form(&mut has))?;
        Ok(has)
    }

    pub fn has_xfa(&self) -> Result<bool> {
        let mut has = false;
        c_call!(self.ptr(), dpdf_editor_has_xfa(&mut has))?;
        Ok(has)
    }

    /// Provisional: may change after the ABI freeze (spec §1.6).
    pub fn has_form_on_page(&self, page_no: i32) -> Result<bool> {
        let mut has = false;
        c_call!(self.ptr(), dpdf_editor_has_form_on_page(page_no, &mut has))?;
        Ok(has)
    }

    /// A view of page `page_no` as it is now (Python's `get_page`).
    pub fn get_page(&self, page_no: i32) -> Result<PdfEditorPage> {
        self.new_page(|out, err| {
            // SAFETY: a live editor; out-variables.
            unsafe { sys::dpdf_editor_get_page(self.ptr(), page_no, out, err) }
        })
    }

    /// Views of the pages showing the field `name` (fully qualified), in page order; no such
    /// field is `InvalidArgument`.
    pub fn get_pages_showing_field(&self, name: &str) -> Result<Vec<PdfEditorPage>> {
        let name = c_string(name)?;
        let (mut views, mut count) = (ptr::null_mut(), 0);
        c_call!(
            self.ptr(),
            dpdf_editor_get_pages_showing_field(name.as_ptr(), &mut views, &mut count)
        )?;
        // SAFETY: the views array of the successful call above.
        unsafe { take_views(views, count) }
    }

    /// The page number of a view of this editor; a view of another editor is `InvalidArgument`.
    pub fn get_page_no(&self, page: &PdfEditorPage) -> Result<i32> {
        let mut n = 0;
        c_call!(self.ptr(), dpdf_editor_get_page_no(page.ptr(), &mut n))?;
        Ok(n)
    }

    // ---- 4f: encryption, XMP text, a path, JSON dictionaries, typed specs, contents, images ----

    /// Everything written from now on ([`to_bytes`](Self::to_bytes), [`source`](Self::source),
    /// [`write_to_path`](Self::write_to_path)) is encrypted with `algorithm`. The user password
    /// opens the document (empty: anyone may); the owner password (`None`: the user password)
    /// grants everything; text is prepared for the algorithm (AES-256 SASLprep and UTF-8, earlier
    /// ones Latin-1, else UTF-8), bytes are used as given. `permissions`: `PERMIT_*` bits, what the
    /// user password allows (reported, not enforced). Python's defaults: owner `None`,
    /// [`EncryptionAlgorithm::Aes256`], [`PERMIT_ALL`].
    pub fn encrypt(
        &self,
        user_password: Password<'_>,
        owner_password: Option<Password<'_>>,
        algorithm: EncryptionAlgorithm,
        permissions: u32,
    ) -> Result<()> {
        let (user_kind, user) = user_password.raw();
        let (owner_kind, owner) =
            owner_password
                .as_ref()
                .map_or((sys::DPDF_PASSWORD_TEXT, None), |p| {
                    let (kind, bytes) = p.raw();
                    (kind, Some(bytes))
                });
        c_call!(
            self.ptr(),
            dpdf_editor_encrypt(
                user_kind,
                user.as_ptr(),
                user.len(),
                owner_kind,
                owner.map_or(ptr::null(), |o| o.as_ptr()),
                owner.map_or(0, |o| o.len()),
                algorithm as i32,
                permissions
            )
        )
    }

    /// The output is written unencrypted again.
    pub fn remove_encryption(&self) -> Result<()> {
        c_call!(self.ptr(), dpdf_editor_remove_encryption())
    }

    /// [`to_bytes`](Self::to_bytes)'s document written to the file `path`, atomically (4f.3, spec
    /// §11): links followed; a target that is not a regular file or has several hard links is
    /// refused; the bytes go to a temporary sibling with the target's owner, mode and ACL, flushed,
    /// then renamed over the target unless it changed meanwhile. A failure is `Write` and leaves
    /// the target unchanged and no temporary file. An empty path, and a path that is not UTF-8
    /// (the C call takes UTF-8), are `InvalidArgument`.
    pub fn write_to_path(&self, path: impl AsRef<Path>) -> Result<()> {
        let path = c_path(path.as_ref())?;
        c_call!(self.ptr(), dpdf_editor_write_to_path(path.as_ptr()))
    }

    /// The XMP packet as text (4f.1, Python's `str` form): a leading U+FEFF is dropped and the
    /// text is written in the encoding its XML declaration names (UTF-8 without one; UTF-16 and
    /// UTF-32 with a little-endian BOM). `InvalidArgument`: another declared encoding, a
    /// character the encoding cannot hold.
    ///
    /// Provisional: may change after the ABI freeze (spec §1.6).
    pub fn set_xmp_metadata_text(&self, text: &str) -> Result<()> {
        c_call!(
            self.ptr(),
            dpdf_editor_set_xmp_metadata_text(text.as_ptr().cast(), text.len())
        )
    }

    /// `/ViewerPreferences` from a JSON object keyed by PDF name (L111,
    /// `docs/api/schemas/pdf-dictionary.v1.schema.json`); `None` removes it. Text that is not
    /// such an object is `InvalidArgument`, before any change.
    ///
    /// Provisional: may change after the ABI freeze (spec §1.6).
    pub fn set_viewer_preferences(&self, json: Option<&str>) -> Result<()> {
        let json = c_opt(json)?;
        c_call!(
            self.ptr(),
            dpdf_editor_set_viewer_preferences(opt_ptr(&json))
        )
    }

    /// Adds the annotation, a JSON object as for
    /// [`set_viewer_preferences`](Self::set_viewer_preferences) (`"/Subtype"` and `"/Rect"`
    /// required: `InvalidEdit` without), to page `page_no`; returns the created annotation as JSON
    /// text, in the shape of [`PdfEditorPage::annotations`] (F5).
    pub fn add_annotation(&self, page_no: i32, json: &str) -> Result<String> {
        let json_text = c_string(json)?;
        self::json(|created, err| {
            // SAFETY: a live editor; `json_text` lives across the call; out-variables of `json`.
            unsafe {
                sys::dpdf_editor_add_annotation(
                    self.ptr(),
                    page_no,
                    json_text.as_ptr(),
                    created,
                    err,
                )
            }
        })
    }

    /// A new bookmark, the last child of `parent` (`None`: the top level); returns its id (the
    /// [`OutlineTable`](crate::OutlineTable)'s `object`). A page and a url together, a position
    /// without a page, or a color outside 0..=1 is `InvalidArgument`.
    pub fn add_outline_item(&self, item: &OutlineItem, parent: Option<i32>) -> Result<i32> {
        let title = c_string(&item.title)?;
        let url = c_opt(item.url.as_deref())?;
        let c = sys::dpdf_outline_item_t {
            struct_size: size_of::<sys::dpdf_outline_item_t>() as u32,
            fields: (sys::DPDF_OUTLINE_TITLE
                | sys::DPDF_OUTLINE_PAGE
                | sys::DPDF_OUTLINE_URL
                | sys::DPDF_OUTLINE_LEFT
                | sys::DPDF_OUTLINE_TOP
                | sys::DPDF_OUTLINE_ZOOM
                | sys::DPDF_OUTLINE_COLOR
                | sys::DPDF_OUTLINE_BOLD
                | sys::DPDF_OUTLINE_ITALIC
                | sys::DPDF_OUTLINE_OPEN) as u32,
            title: title.as_ptr(),
            page_no: absent(item.page_no)?,
            url_or_null: opt_ptr(&url),
            left_or_null: opt_ref(&item.left),
            top_or_null: opt_ref(&item.top),
            zoom_or_null: opt_ref(&item.zoom),
            color_or_null: item.color.as_ref().map_or(ptr::null(), |c| c.as_ptr()),
            bold: item.bold,
            italic: item.italic,
            is_open: item.is_open,
        };
        let mut id = 0;
        c_call!(
            self.ptr(),
            dpdf_editor_add_outline_item(&c, parent.unwrap_or(0), &mut id)
        )?;
        Ok(id)
    }

    /// Changes the members of bookmark `item_id` that `changes` gives.
    ///
    /// Provisional: may change after the ABI freeze (spec §1.6).
    pub fn update_outline_item(&self, item_id: i32, changes: &OutlineChanges) -> Result<()> {
        let mut fields = 0;
        let mut mark = |given: bool, bit: i32| {
            if given {
                fields |= bit as u32;
            }
        };
        mark(changes.title.is_some(), sys::DPDF_OUTLINE_TITLE);
        mark(changes.page_no.is_some(), sys::DPDF_OUTLINE_PAGE);
        mark(changes.url.is_some(), sys::DPDF_OUTLINE_URL);
        mark(changes.left.is_some(), sys::DPDF_OUTLINE_LEFT);
        mark(changes.top.is_some(), sys::DPDF_OUTLINE_TOP);
        mark(changes.zoom.is_some(), sys::DPDF_OUTLINE_ZOOM);
        mark(changes.color.is_some(), sys::DPDF_OUTLINE_COLOR);
        mark(changes.bold.is_some(), sys::DPDF_OUTLINE_BOLD);
        mark(changes.italic.is_some(), sys::DPDF_OUTLINE_ITALIC);
        mark(changes.is_open.is_some(), sys::DPDF_OUTLINE_OPEN);
        let title = c_opt(changes.title.as_deref())?;
        let url = c_opt(changes.url.clone().flatten().as_deref())?;
        let (left, top, zoom) = (
            changes.left.flatten(),
            changes.top.flatten(),
            changes.zoom.flatten(),
        );
        let color = changes.color.flatten();
        let c = sys::dpdf_outline_item_t {
            struct_size: size_of::<sys::dpdf_outline_item_t>() as u32,
            fields,
            title: opt_ptr(&title),
            page_no: absent(changes.page_no.flatten())?,
            url_or_null: opt_ptr(&url),
            left_or_null: opt_ref(&left),
            top_or_null: opt_ref(&top),
            zoom_or_null: opt_ref(&zoom),
            color_or_null: color.as_ref().map_or(ptr::null(), |c| c.as_ptr()),
            bold: changes.bold.unwrap_or(false),
            italic: changes.italic.unwrap_or(false),
            is_open: changes.is_open.unwrap_or(true),
        };
        c_call!(self.ptr(), dpdf_editor_update_outline_item(item_id, &c))
    }

    /// A new text field `name` (new in the form, no period) over `rect` on `page_no`, showing
    /// `value` in Helvetica at `font_size`. Python's defaults: `value` `None`, `multiline` false,
    /// `font_size` 12, `read_only` and `required` false, `tooltip` `None`. What the form refuses
    /// (a used name) is `InvalidEdit`.
    ///
    /// Provisional: may change after the ABI freeze (spec §1.6).
    #[allow(clippy::too_many_arguments)] // Python's parameters
    pub fn add_text_field(
        &self,
        page_no: i32,
        name: &str,
        rect: Rect,
        value: Option<&str>,
        multiline: bool,
        font_size: f64,
        read_only: bool,
        required: bool,
        tooltip: Option<&str>,
    ) -> Result<()> {
        let name = c_string(name)?;
        let (value, tooltip) = (c_opt(value)?, c_opt(tooltip)?);
        let r = [rect.x0, rect.y0, rect.x1, rect.y1];
        c_call!(
            self.ptr(),
            dpdf_editor_add_text_field(
                page_no,
                name.as_ptr(),
                r.as_ptr(),
                opt_ptr(&value),
                multiline,
                font_size,
                read_only,
                required,
                opt_ptr(&tooltip)
            )
        )
    }

    /// A new checkbox (its on state `"/Yes"`). Python's defaults: `checked`, `read_only`,
    /// `required` false, `tooltip` `None`.
    ///
    /// Provisional: may change after the ABI freeze (spec §1.6).
    #[allow(clippy::too_many_arguments)] // Python's parameters
    pub fn add_checkbox(
        &self,
        page_no: i32,
        name: &str,
        rect: Rect,
        checked: bool,
        read_only: bool,
        required: bool,
        tooltip: Option<&str>,
    ) -> Result<()> {
        let (name, tooltip) = (c_string(name)?, c_opt(tooltip)?);
        let r = [rect.x0, rect.y0, rect.x1, rect.y1];
        c_call!(
            self.ptr(),
            dpdf_editor_add_checkbox(
                page_no,
                name.as_ptr(),
                r.as_ptr(),
                checked,
                read_only,
                required,
                opt_ptr(&tooltip)
            )
        )
    }

    /// A new choice field listing `options`; `value` must be one of them unless `editable`.
    /// Python's defaults: `value` `None`, `editable` false, `font_size` 12, `read_only`,
    /// `required` false, `tooltip` `None`.
    ///
    /// Provisional: may change after the ABI freeze (spec §1.6).
    #[allow(clippy::too_many_arguments)] // Python's parameters
    pub fn add_choice_field(
        &self,
        page_no: i32,
        name: &str,
        rect: Rect,
        options: &[&str],
        value: Option<&str>,
        editable: bool,
        font_size: f64,
        read_only: bool,
        required: bool,
        tooltip: Option<&str>,
    ) -> Result<()> {
        let name = c_string(name)?;
        let options = c_strings(options)?;
        let option_ptrs = ptrs(&options);
        let (value, tooltip) = (c_opt(value)?, c_opt(tooltip)?);
        let r = [rect.x0, rect.y0, rect.x1, rect.y1];
        c_call!(
            self.ptr(),
            dpdf_editor_add_choice_field(
                page_no,
                name.as_ptr(),
                r.as_ptr(),
                option_ptrs.as_ptr(),
                option_ptrs.len(),
                opt_ptr(&value),
                editable,
                font_size,
                read_only,
                required,
                opt_ptr(&tooltip)
            )
        )
    }

    /// A new radio group: one button per `(state, rect)`, in order (states distinct, else
    /// `InvalidArgument`), `selected` on. Python's defaults: `selected` `None`, `read_only`,
    /// `required` false, `tooltip` `None`.
    ///
    /// Provisional: may change after the ABI freeze (spec §1.6).
    #[allow(clippy::too_many_arguments)] // Python's parameters
    pub fn add_radio_group(
        &self,
        page_no: i32,
        name: &str,
        buttons: &[(&str, Rect)],
        selected: Option<&str>,
        read_only: bool,
        required: bool,
        tooltip: Option<&str>,
    ) -> Result<()> {
        let name = c_string(name)?;
        let states = c_strings(&buttons.iter().map(|(s, _)| *s).collect::<Vec<_>>())?;
        let state_ptrs = ptrs(&states);
        let rects: Vec<f64> = buttons
            .iter()
            .flat_map(|(_, r)| [r.x0, r.y0, r.x1, r.y1])
            .collect();
        let (selected, tooltip) = (c_opt(selected)?, c_opt(tooltip)?);
        c_call!(
            self.ptr(),
            dpdf_editor_add_radio_group(
                page_no,
                name.as_ptr(),
                state_ptrs.as_ptr(),
                rects.as_ptr(),
                state_ptrs.len(),
                opt_ptr(&selected),
                read_only,
                required,
                opt_ptr(&tooltip)
            )
        )
    }

    /// A new, empty signature field. Python's defaults: `required` false, `tooltip` `None`.
    ///
    /// Provisional: may change after the ABI freeze (spec §1.6).
    pub fn add_signature_field(
        &self,
        page_no: i32,
        name: &str,
        rect: Rect,
        required: bool,
        tooltip: Option<&str>,
    ) -> Result<()> {
        let (name, tooltip) = (c_string(name)?, c_opt(tooltip)?);
        let r = [rect.x0, rect.y0, rect.x1, rect.y1];
        c_call!(
            self.ptr(),
            dpdf_editor_add_signature_field(
                page_no,
                name.as_ptr(),
                r.as_ptr(),
                required,
                opt_ptr(&tooltip)
            )
        )
    }

    /// Changes the members of form field `name` that `changes` gives.
    ///
    /// Provisional: may change after the ABI freeze (spec §1.6).
    pub fn update_form_field(&self, name: &str, changes: &FieldChanges) -> Result<()> {
        let name = c_string(name)?;
        let new_name = c_opt(changes.new_name.as_deref())?;
        let tooltip = c_opt(changes.tooltip.clone().flatten().as_deref())?;
        let options = changes
            .options
            .as_ref()
            .map(|o| o.iter().map(|s| c_string(s)).collect::<Result<Vec<_>>>())
            .transpose()?;
        let option_ptrs = options.as_deref().map(ptrs).unwrap_or_default();
        let mut c = sys::dpdf_field_changes_t {
            struct_size: size_of::<sys::dpdf_field_changes_t>() as u32,
            fields: 0,
            new_name: opt_ptr(&new_name),
            rect: [0.0; 4],
            read_only: changes.read_only.unwrap_or(false),
            required: changes.required.unwrap_or(false),
            tooltip_or_null: opt_ptr(&tooltip),
            options: option_ptrs.as_ptr(),
            option_count: option_ptrs.len(),
        };
        let mut mark = |given: bool, bit: i32| {
            if given {
                c.fields |= bit as u32;
            }
        };
        mark(changes.new_name.is_some(), sys::DPDF_FIELD_NAME);
        mark(changes.rect.is_some(), sys::DPDF_FIELD_RECT);
        mark(changes.read_only.is_some(), sys::DPDF_FIELD_READ_ONLY);
        mark(changes.required.is_some(), sys::DPDF_FIELD_REQUIRED);
        mark(changes.tooltip.is_some(), sys::DPDF_FIELD_TOOLTIP);
        mark(changes.options.is_some(), sys::DPDF_FIELD_OPTIONS);
        if let Some(r) = changes.rect {
            c.rect = [r.x0, r.y0, r.x1, r.y1];
        }
        c_call!(self.ptr(), dpdf_editor_update_form_field(name.as_ptr(), &c))
    }

    /// The outline as linked contents pages before `before_page_no` (4f.2, b11): every bookmark
    /// (deeper than `max_depth` left out; `None`: none) a line indented by its depth, with its
    /// page's label; `title` above, in a standard `font` at `size`. The pages take `page_size`,
    /// else that of the page they precede, else A4. No outline: no pages. Returns views of the new
    /// pages. Python's defaults: `before_page_no` 1, `title` `"Contents"`, `font`
    /// `Helvetica`, `size` 11, `max_depth` and `page_size` `None`.
    ///
    /// Provisional: may change after the ABI freeze (spec §1.6).
    pub fn add_table_of_contents(
        &self,
        before_page_no: i32,
        title: &str,
        font: StandardFont,
        size: f64,
        max_depth: Option<i32>,
        page_size: Option<PageSize>,
    ) -> Result<Vec<PdfEditorPage>> {
        let title = c_string(title)?;
        let (name, dimensions) = page_size_args(page_size);
        let (mut views, mut count) = (ptr::null_mut(), 0);
        c_call!(
            self.ptr(),
            dpdf_editor_add_table_of_contents(
                before_page_no,
                title.as_ptr(),
                font as i32,
                size,
                opt_ref(&max_depth),
                name,
                dimensions.as_ref().map_or(ptr::null(), |d| d.as_ptr()),
                &mut views,
                &mut count
            )
        )?;
        // SAFETY: the views array of the successful call above.
        unsafe { take_views(views, count) }
    }

    /// One page per picture before `before_page_no` (`None`: after the last page), in one edit
    /// (all or none) (4f.2, b12). Without a page size a page is its image at `dpi` (else the
    /// picture's, else 72) plus `margin` on every side; with one the image is centred and scaled
    /// to fill the page inside the margin. Returns views of the new pages. Python's defaults:
    /// `margin` 0, `dpi` `None`. What the engine refuses in a picture is `InvalidEdit`.
    ///
    /// Provisional: may change after the ABI freeze (spec §1.6).
    pub fn add_images(
        &self,
        pictures: &[Picture<'_>],
        before_page_no: Option<i32>,
        page_size: Option<PageSize>,
        margin: f64,
        dpi: Option<f64>,
    ) -> Result<Vec<PdfEditorPage>> {
        let before = absent(before_page_no)?;
        let (name, dimensions) = page_size_args(page_size);
        let c: Vec<sys::dpdf_picture_t> = pictures
            .iter()
            .map(|p| sys::dpdf_picture_t {
                struct_size: size_of::<sys::dpdf_picture_t>() as u32,
                width: p.width,
                height: p.height,
                colorspace: p.colorspace as i32,
                data: p.data.as_ptr(),
                data_size: p.data.len(),
                is_jpeg: p.is_jpeg,
                invert: p.invert,
                alpha_or_null: p.alpha.map_or(ptr::null(), <[u8]>::as_ptr),
                alpha_size: p.alpha.map_or(0, <[u8]>::len),
                dpi_or_null: p.dpi.as_ref().map_or(ptr::null(), |d| d.as_ptr()),
                rotate: p.rotate,
            })
            .collect();
        let (mut views, mut count) = (ptr::null_mut(), 0);
        c_call!(
            self.ptr(),
            dpdf_editor_add_images(
                c.as_ptr(),
                c.len(),
                before,
                name,
                dimensions.as_ref().map_or(ptr::null(), |d| d.as_ptr()),
                margin,
                opt_ref(&dpi),
                &mut views,
                &mut count
            )
        )?;
        // SAFETY: the views array of the successful call above.
        unsafe { take_views(views, count) }
    }
}
