use crate::c_string;
use crate::error::{call, Error, ErrorKind, Result};
use crate::handle::Handle;
use docling_pdf_sys as sys;
use std::fmt;
use std::marker::PhantomData;
use std::mem::{align_of, size_of};
use std::ops::BitOr;
use std::slice;

type MapFn = unsafe extern "C" fn(
    *const sys::dpdf_page_t,
    f64,
    f64,
    f64,
    f64,
    *mut f64,
    *mut f64,
    *mut f64,
    *mut f64,
    *mut *mut sys::dpdf_error_t,
) -> sys::dpdf_status;

/// The cell tables of a page.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
#[non_exhaustive]
#[repr(i32)]
pub enum CellKind {
    CharCells = sys::DPDF_TABLE_CHAR_CELLS,
    WordCells = sys::DPDF_TABLE_WORD_CELLS,
    LineCells = sys::DPDF_TABLE_LINE_CELLS,
}

/// A box: `x0`, `y0` (left, bottom), `x1`, `y1` (right, top). Each use names its frame: the page
/// frame (a parsed page: after `/Rotate`, origin at the `page_boundary` box's bottom-left corner) or
/// PDF user space (the editor; spec §7).
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Rect {
    pub x0: f64,
    pub y0: f64,
    pub x1: f64,
    pub y1: f64,
}

/// A page's boxes in the page frame (the crop box reads `0 0 width height` on a crop-box decode; a
/// larger media box can go negative), the page frame's size, `/Rotate` and `/UserUnit` (spec §7).
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Geometry {
    pub media: Rect,
    pub crop: Rect,
    pub bleed: Rect,
    pub trim: Rect,
    pub art: Rect,
    /// The page frame's size (the `page_boundary` box, the crop box by default, after `/Rotate`).
    pub width: f64,
    pub height: f64,
    /// The `/Rotate` the decoder applied: 0, 90, 180 or 270.
    pub rotation: i32,
    /// `/UserUnit`, 1 when absent.
    pub user_unit: f64,
}

/// [`Page::text`]'s modes.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
#[non_exhaustive]
#[repr(i32)]
pub enum TextMode {
    /// The line cells' text, joined by `\n`.
    Plain = sys::DPDF_TEXT_PLAIN,
    /// The word cells on a character grid that keeps columns, indentation and blank lines.
    Layout = sys::DPDF_TEXT_LAYOUT,
}

/// [`CellTable::visibility`]'s values: whether a cell's glyphs leave ink on the page, and if not, why
/// (spec §8.1).
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
#[non_exhaustive]
#[repr(i32)]
pub enum TextVisibility {
    /// Filled and/or stroked.
    Painted = sys::DPDF_TEXT_VISIBILITY_PAINTED,
    /// `Tr` 3: neither filled nor stroked.
    Invisible = sys::DPDF_TEXT_VISIBILITY_INVISIBLE,
    /// `Tr` 7: only added to the clip, never painted through.
    ClipOnly = sys::DPDF_TEXT_VISIBILITY_CLIP_ONLY,
    /// Entirely outside the clip in force.
    ClippedOut = sys::DPDF_TEXT_VISIBILITY_CLIPPED_OUT,
    /// Every paint its mode uses has alpha 0.
    Transparent = sys::DPDF_TEXT_VISIBILITY_TRANSPARENT,
    /// Covered entirely by a later opaque paint ([`DecodeOptions::detect_occluded_text`](crate::DecodeOptions)).
    Occluded = sys::DPDF_TEXT_VISIBILITY_OCCLUDED,
    /// A value newer than this crate (output value sets may grow, spec §1.6): the C number.
    Unrecognized(i32),
}

impl TextVisibility {
    /// The value of a `visibility` column entry.
    pub fn from_code(code: i32) -> TextVisibility {
        match code {
            sys::DPDF_TEXT_VISIBILITY_PAINTED => TextVisibility::Painted,
            sys::DPDF_TEXT_VISIBILITY_INVISIBLE => TextVisibility::Invisible,
            sys::DPDF_TEXT_VISIBILITY_CLIP_ONLY => TextVisibility::ClipOnly,
            sys::DPDF_TEXT_VISIBILITY_CLIPPED_OUT => TextVisibility::ClippedOut,
            sys::DPDF_TEXT_VISIBILITY_TRANSPARENT => TextVisibility::Transparent,
            sys::DPDF_TEXT_VISIBILITY_OCCLUDED => TextVisibility::Occluded,
            other => TextVisibility::Unrecognized(other),
        }
    }

    /// The C number (`DPDF_TEXT_VISIBILITY_*`).
    pub fn code(self) -> i32 {
        match self {
            TextVisibility::Painted => sys::DPDF_TEXT_VISIBILITY_PAINTED,
            TextVisibility::Invisible => sys::DPDF_TEXT_VISIBILITY_INVISIBLE,
            TextVisibility::ClipOnly => sys::DPDF_TEXT_VISIBILITY_CLIP_ONLY,
            TextVisibility::ClippedOut => sys::DPDF_TEXT_VISIBILITY_CLIPPED_OUT,
            TextVisibility::Transparent => sys::DPDF_TEXT_VISIBILITY_TRANSPARENT,
            TextVisibility::Occluded => sys::DPDF_TEXT_VISIBILITY_OCCLUDED,
            TextVisibility::Unrecognized(code) => code,
        }
    }
}

/// [`Page::shape_lines`]'s options; the defaults are both directions and `1e-3`.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct ShapeLineOptions {
    pub horizontal: bool,
    pub vertical: bool,
    /// Finite, `>= 0`.
    pub tolerance: f64,
}

impl Default for ShapeLineOptions {
    fn default() -> Self {
        ShapeLineOptions {
            horizontal: true,
            vertical: true,
            tolerance: 1e-3,
        }
    }
}

/// What [`Page::intersects`] looks at; combine with `|`.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
pub struct ContentMask(u32);

impl ContentMask {
    pub const CHARS: ContentMask = ContentMask(sys::DPDF_CONTENT_CHARS as u32);
    pub const SHAPES: ContentMask = ContentMask(sys::DPDF_CONTENT_SHAPES as u32);
    pub const BITMAPS: ContentMask = ContentMask(sys::DPDF_CONTENT_BITMAPS as u32);
}

impl BitOr for ContentMask {
    type Output = ContentMask;
    fn bitor(self, other: ContentMask) -> ContentMask {
        ContentMask(self.0 | other.0)
    }
}

/// A parsed page (spec §7). `Clone + Send + Sync`: any number of threads may use one page at once
/// (spec §1.4, 4c). Clone = retain. Its tables and images are independent of it.
#[derive(Clone)]
pub struct Page(pub(crate) Handle<sys::dpdf_page_t>);

// The C page is immutable once published: every page call reads the finished page and builds its
// result in a new handle (a render its own renderer and caches, an encoded image its own bytes);
// the lazy text and column indices are built once under `call_once`, and the process font caches
// are locked. Certified under TSan for renders, text, tables and queries (4c.1) and encoded images
// (4c.4) on one page from four threads.
unsafe impl Send for Page {}
unsafe impl Sync for Page {}

impl fmt::Debug for Page {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.debug_struct("Page")
            .field("number", &self.number())
            .finish()
    }
}

impl Page {
    /// 1-based.
    pub fn number(&self) -> i32 {
        let mut n = 0;
        unsafe { sys::dpdf_page_number(self.0.as_ptr(), &mut n) };
        n
    }

    /// The `renderable` of the request that selected the page.
    pub fn is_renderable(&self) -> bool {
        let mut r = false;
        unsafe { sys::dpdf_page_is_renderable(self.0.as_ptr(), &mut r) };
        r
    }

    pub fn cells(&self, kind: CellKind) -> Result<CellTable> {
        self.table(kind as i32).map(CellTable)
    }

    pub fn shapes(&self) -> Result<ShapeTable> {
        self.table(sys::DPDF_TABLE_SHAPES).map(ShapeTable)
    }

    pub fn images(&self) -> Result<ImageTable> {
        self.table(sys::DPDF_TABLE_IMAGES).map(ImageTable)
    }

    pub fn widgets(&self) -> Result<WidgetTable> {
        self.table(sys::DPDF_TABLE_WIDGETS).map(WidgetTable)
    }

    pub fn hyperlinks(&self) -> Result<LinkTable> {
        self.table(sys::DPDF_TABLE_HYPERLINKS).map(LinkTable)
    }

    /// Every dictionary of the page's `/Annots`, by position (spec §8.13); [`Page::widgets`] and
    /// [`Page::hyperlinks`] are subsets of it (their `annotation` column).
    pub fn annotations(&self) -> Result<AnnotationTable> {
        self.table(sys::DPDF_TABLE_ANNOTATIONS).map(AnnotationTable)
    }

    /// Seconds summed per step (spec §8.6); a parser page also has `make_page_decoder` and
    /// `page_total` (the worker's whole time on the page, at least the sum of
    /// `make_page_decoder`, `decode_page`, `create_word_cells`, `create_line_cells` and
    /// `render_page`).
    pub fn timings(&self) -> Result<TimingTable> {
        self.table(sys::DPDF_TABLE_TIMINGS).map(TimingTable)
    }

    pub fn geometry(&self) -> Geometry {
        let p = self.0.as_ptr();
        let rect = |kind| {
            let mut r = Rect::default();
            // cannot fail: a valid page and box
            let _ = call(|err| unsafe {
                sys::dpdf_page_box(p, kind, &mut r.x0, &mut r.y0, &mut r.x1, &mut r.y1, err)
            });
            r
        };
        let mut g = Geometry {
            media: rect(sys::DPDF_BOX_MEDIA),
            crop: rect(sys::DPDF_BOX_CROP),
            bleed: rect(sys::DPDF_BOX_BLEED),
            trim: rect(sys::DPDF_BOX_TRIM),
            art: rect(sys::DPDF_BOX_ART),
            ..Geometry::default()
        };
        unsafe {
            sys::dpdf_page_size(p, &mut g.width, &mut g.height);
            sys::dpdf_page_rotation(p, &mut g.rotation);
            sys::dpdf_page_user_unit(p, &mut g.user_unit);
        }
        g
    }

    /// The page text, copied once (the page keeps the text of each mode it was asked for).
    /// `MissingContent` when the line cells (`Plain`) or word cells (`Layout`) were not created.
    pub fn text(&self, mode: TextMode) -> Result<String> {
        let mut span = sys::dpdf_span_t {
            data: std::ptr::null(),
            length: 0,
        };
        call(|err| unsafe { sys::dpdf_page_text(self.0.as_ptr(), mode as i32, &mut span, err) })?;
        let bytes = if span.length == 0 {
            &[]
        } else {
            unsafe { slice::from_raw_parts(span.data.cast::<u8>(), span.length as usize) }
        };
        String::from_utf8(bytes.to_vec())
            .map_err(|e| Error::new(ErrorKind::Internal, format!("page text: {e}")))
    }

    /// The visible stroked segments within `tolerance` of horizontal or vertical, one box each.
    pub fn shape_lines(&self, options: ShapeLineOptions) -> Result<BoxTable> {
        Handle::create(|out, err| unsafe {
            sys::dpdf_page_shape_lines(
                self.0.as_ptr(),
                options.horizontal,
                options.vertical,
                options.tolerance,
                out,
                err,
            )
        })
        .map(BoxTable)
    }

    /// The bounds of each group of visible shapes whose boxes touch within `tolerance`.
    pub fn connected_shape_bounds(&self, tolerance: f64) -> Result<BoxTable> {
        Handle::create(|out, err| unsafe {
            sys::dpdf_page_connected_shape_bounds(self.0.as_ptr(), tolerance, out, err)
        })
        .map(BoxTable)
    }

    fn table(&self, kind: i32) -> Result<Handle<sys::dpdf_table_t>> {
        Handle::create(|out, err| unsafe { sys::dpdf_page_table(self.0.as_ptr(), kind, out, err) })
    }

    /// [`Page::render_with`] with only the scale set (multiples of 72 ppi); needs a renderable
    /// page.
    pub fn render(&self, scale: f64) -> Result<Image> {
        Handle::create(|out, err| unsafe {
            sys::dpdf_page_render(self.0.as_ptr(), scale, out, err)
        })
        .map(Image)
    }

    /// The eager image when `config` gives the same canvas size and every other option is equal
    /// (no render), else a render now; with a crop, a copy of that region. Needs a renderable page.
    pub fn render_with(&self, config: &RenderConfig) -> Result<Image> {
        let c = config.to_c()?;
        Handle::create(|out, err| unsafe {
            sys::dpdf_page_render_with_config(self.0.as_ptr(), c.0, out, err)
        })
        .map(Image)
    }

    /// [`Page::render_with`] at `scale` with the crop `rect` (page frame) and the page's eager
    /// options. At a scale other than the eager one the page is rendered once into the page's one
    /// slot, which later crops at that scale reuse; a crop at a new scale replaces it.
    pub fn crop(&self, rect: Rect, scale: f64) -> Result<Image> {
        Handle::create(|out, err| unsafe {
            sys::dpdf_page_crop(
                self.0.as_ptr(),
                rect.x0,
                rect.y0,
                rect.x1,
                rect.y1,
                scale,
                out,
                err,
            )
        })
        .map(Image)
    }

    /// Frees [`Page::crop`]'s slot; images already cut stay.
    pub fn release_render_cache(&self) {
        unsafe { sys::dpdf_page_release_render_cache(self.0.as_ptr()) }
    }

    /// `IMAGES` row `index` decoded now at its stored resolution, RGBA with straight alpha (its
    /// soft mask or `/Mask`; a stencil in its fill colour); nothing is cached. Needs a renderable
    /// page or [`DecodeOptions::keep_image_bytes`](crate::DecodeOptions); `Unsupported` for 16 bits
    /// per component and `/Lab`.
    pub fn decoded_image(&self, index: usize) -> Result<Image> {
        Handle::create(|out, err| unsafe {
            sys::dpdf_page_decoded_image(self.0.as_ptr(), index, out, err)
        })
        .map(Image)
    }

    /// One encoded image per `IMAGES` row, in its order; each call builds the bytes anew.
    /// `MissingContent` without [`DecodeOptions::keep_image_bytes`](crate::DecodeOptions) or
    /// with `keep_bitmaps` off.
    pub fn encoded_images(&self) -> Result<Vec<EncodedImage>> {
        let mut n = 0;
        call(|err| unsafe { sys::dpdf_page_encoded_image_count(self.0.as_ptr(), &mut n, err) })?;
        (0..n).map(|i| self.encoded_image(i)).collect()
    }

    /// The image of `IMAGES` row `index`; `InvalidArgument` past the end.
    pub fn encoded_image(&self, index: usize) -> Result<EncodedImage> {
        Handle::create(|out, err| unsafe {
            sys::dpdf_page_encoded_image(self.0.as_ptr(), index, out, err)
        })
        .map(EncodedImage)
    }

    /// A rect of PDF user space in this page's page frame (the frame it was decoded with), ordered
    /// (`x0 <= x1`, `y0 <= y1`).
    pub fn from_user_space(&self, rect: Rect) -> Result<Rect> {
        self.map(sys::dpdf_page_from_user_space, rect)
    }

    /// A point of PDF user space in this page's page frame.
    pub fn from_user_space_point(&self, x: f64, y: f64) -> Result<(f64, f64)> {
        let r = self.from_user_space(Rect {
            x0: x,
            y0: y,
            x1: x,
            y1: y,
        })?;
        Ok((r.x0, r.y0))
    }

    /// A page frame rect back in PDF user space, ordered; the inverse of [`Page::from_user_space`].
    pub fn to_user_space(&self, rect: Rect) -> Result<Rect> {
        self.map(sys::dpdf_page_to_user_space, rect)
    }

    /// A page frame point back in PDF user space.
    pub fn to_user_space_point(&self, x: f64, y: f64) -> Result<(f64, f64)> {
        let r = self.to_user_space(Rect {
            x0: x,
            y0: y,
            x1: x,
            y1: y,
        })?;
        Ok((r.x0, r.y0))
    }

    fn map(&self, f: MapFn, r: Rect) -> Result<Rect> {
        let mut o = Rect::default();
        call(|err| unsafe {
            f(
                self.0.as_ptr(),
                r.x0,
                r.y0,
                r.x1,
                r.y1,
                &mut o.x0,
                &mut o.y0,
                &mut o.x1,
                &mut o.y1,
                err,
            )
        })?;
        Ok(o)
    }

    /// Whether content hits `rect` (page frame).
    pub fn intersects(&self, rect: Rect, mask: ContentMask) -> Result<bool> {
        let mut hit = false;
        call(|err| unsafe {
            sys::dpdf_page_intersects(
                self.0.as_ptr(),
                rect.x0,
                rect.y0,
                rect.x1,
                rect.y1,
                mask.0,
                &mut hit,
                err,
            )
        })?;
        Ok(hit)
    }
}

// ---- tables and columns ------------------------------------------------------

/// A column element type.
pub trait Element: Copy + private::Sealed {
    #[doc(hidden)]
    const DTYPE: i32;
}

mod private {
    pub trait Sealed {}
    impl Sealed for f64 {}
    impl Sealed for i32 {}
    impl Sealed for u8 {}
    impl Sealed for i64 {}
}

impl Element for f64 {
    const DTYPE: i32 = sys::DPDF_DTYPE_F64;
}
impl Element for i32 {
    const DTYPE: i32 = sys::DPDF_DTYPE_I32;
}
impl Element for u8 {
    const DTYPE: i32 = sys::DPDF_DTYPE_U8;
}
impl Element for i64 {
    const DTYPE: i32 = sys::DPDF_DTYPE_I64;
}

/// A column descriptor and the table it points into (retained).
#[derive(Clone)]
struct Raw {
    _table: Handle<sys::dpdf_table_t>,
    data: *const u8,
    len: usize,
    stride: usize,
}

// The table is read-only (spec §1.4).
unsafe impl Send for Raw {}
unsafe impl Sync for Raw {}

impl Raw {
    fn new(table: &Handle<sys::dpdf_table_t>, field: &str, dtype: i32) -> Result<Raw> {
        let name = c_string(field)?;
        let mut c = sys::dpdf_column_t {
            data: std::ptr::null(),
            length: 0,
            stride: 0,
            dtype: 0,
            reserved: 0,
        };
        call(|err| unsafe { sys::dpdf_table_column(table.as_ptr(), name.as_ptr(), &mut c, err) })?;
        if c.dtype != dtype {
            return Err(Error::new(
                ErrorKind::InvalidArgument,
                format!("field {field} has dtype {}", c.dtype),
            ));
        }
        Ok(Raw {
            _table: table.clone(),
            data: c.data.cast(),
            len: c.length as usize,
            stride: c.stride as usize,
        })
    }

    /// Row `i < len`.
    unsafe fn row(&self, i: usize) -> *const u8 {
        self.data.add(i * self.stride)
    }

    /// The span of row `i < len` (a SPAN dtype).
    unsafe fn span<T>(&self, i: usize) -> &[T] {
        let span = self.row(i).cast::<sys::dpdf_span_t>().read_unaligned();
        if span.length == 0 {
            &[]
        } else {
            slice::from_raw_parts(span.data.cast(), span.length as usize)
        }
    }
}

pub(crate) fn table_len(table: &Handle<sys::dpdf_table_t>) -> usize {
    let mut n = 0;
    unsafe { sys::dpdf_table_row_count(table.as_ptr(), &mut n) };
    n as usize
}

/// A scalar column (`f64`, `i32`, `u8`, `i64`): row `i` is `stride` bytes after row `i - 1`, over the
/// stored cells, so nothing is copied. It retains its table: it stays valid after every other
/// handle is gone. Clone = retain.
#[derive(Clone)]
pub struct Column<T: Element> {
    raw: Raw,
    _t: PhantomData<T>,
}

impl<T: Element> Column<T> {
    pub fn len(&self) -> usize {
        self.raw.len
    }

    pub fn is_empty(&self) -> bool {
        self.raw.len == 0
    }

    /// Bytes between rows.
    pub fn stride(&self) -> usize {
        self.raw.stride
    }

    /// Row `i` (a copy).
    pub fn get(&self, i: usize) -> Option<T> {
        (i < self.raw.len).then(|| unsafe { self.raw.row(i).cast::<T>().read_unaligned() })
    }

    pub fn iter(&self) -> impl Iterator<Item = T> + '_ {
        (0..self.raw.len).map(move |i| unsafe { self.raw.row(i).cast::<T>().read_unaligned() })
    }

    pub fn is_contiguous(&self) -> bool {
        self.raw.stride == size_of::<T>() && self.raw.data as usize % align_of::<T>() == 0
    }

    /// The rows as a slice, borrowed from this column; `None` for a strided column (the cell
    /// columns are strided).
    ///
    /// ```compile_fail,E0716
    /// # fn f(page: &docling_pdf::Page) -> docling_pdf::Result<()> {
    /// // borrowed from a temporary column: does not compile
    /// let xs = page.cells(docling_pdf::CellKind::WordCells)?.r_x0()?.as_slice();
    /// println!("{xs:?}");
    /// # Ok(()) }
    /// ```
    ///
    /// ```no_run
    /// # fn f(page: &docling_pdf::Page) -> docling_pdf::Result<()> {
    /// let x0 = page.cells(docling_pdf::CellKind::WordCells)?.r_x0()?; // keep the column
    /// println!("{:?}", x0.as_slice());
    /// # Ok(()) }
    /// ```
    pub fn as_slice(&self) -> Option<&[T]> {
        if self.raw.len == 0 {
            Some(&[])
        } else if self.is_contiguous() {
            Some(unsafe { slice::from_raw_parts(self.raw.data.cast(), self.raw.len) })
        } else {
            None
        }
    }
}

/// A text column: rows are UTF-8 `&str` borrowed from the column. Retains its table.
#[derive(Clone)]
pub struct TextColumn(Raw);

impl TextColumn {
    pub fn len(&self) -> usize {
        self.0.len
    }

    pub fn is_empty(&self) -> bool {
        self.0.len == 0
    }

    /// Row `i`; `InvalidArgument` out of range, `Internal` if it is not UTF-8.
    ///
    /// ```compile_fail,E0716
    /// # fn f(page: &docling_pdf::Page) -> docling_pdf::Result<()> {
    /// let word = page.cells(docling_pdf::CellKind::WordCells)?.text()?.get(0)?;
    /// println!("{word}");
    /// # Ok(()) }
    /// ```
    pub fn get(&self, i: usize) -> Result<&str> {
        if i >= self.0.len {
            return Err(Error::new(
                ErrorKind::InvalidArgument,
                format!("row {i} of {}", self.0.len),
            ));
        }
        std::str::from_utf8(unsafe { self.0.span::<u8>(i) })
            .map_err(|e| Error::new(ErrorKind::Internal, format!("row {i}: {e}")))
    }

    pub fn iter(&self) -> impl Iterator<Item = Result<&str>> + '_ {
        (0..self.0.len).map(move |i| self.get(i))
    }
}

/// A column of `f64` lists (the shape `x`, `y` and `dash_array`), borrowed from the column.
/// Retains its table.
#[derive(Clone)]
pub struct SpanColumn(Raw);

impl SpanColumn {
    pub fn len(&self) -> usize {
        self.0.len
    }

    pub fn is_empty(&self) -> bool {
        self.0.len == 0
    }

    /// Row `i`, borrowed from the column.
    ///
    /// ```compile_fail,E0716
    /// # fn f(page: &docling_pdf::Page) -> docling_pdf::Result<()> {
    /// let dashes = page.shapes()?.dash_array()?.get(0); // borrowed from a temporary column
    /// println!("{dashes:?}");
    /// # Ok(()) }
    /// ```
    pub fn get(&self, i: usize) -> Option<&[f64]> {
        (i < self.0.len).then(|| unsafe { self.0.span::<f64>(i) })
    }

    pub fn iter(&self) -> impl Iterator<Item = &[f64]> + '_ {
        (0..self.0.len).map(move |i| unsafe { self.0.span::<f64>(i) })
    }
}

/// A column type a table field opens as.
pub(crate) trait Field: Sized {
    fn open(table: &Handle<sys::dpdf_table_t>, field: &str) -> Result<Self>;
}

impl<T: Element> Field for Column<T> {
    fn open(table: &Handle<sys::dpdf_table_t>, field: &str) -> Result<Self> {
        Ok(Column {
            raw: Raw::new(table, field, T::DTYPE)?,
            _t: PhantomData,
        })
    }
}

impl Field for TextColumn {
    fn open(table: &Handle<sys::dpdf_table_t>, field: &str) -> Result<Self> {
        Raw::new(table, field, sys::DPDF_DTYPE_SPAN_UTF8).map(TextColumn)
    }
}

impl Field for SpanColumn {
    fn open(table: &Handle<sys::dpdf_table_t>, field: &str) -> Result<Self> {
        Raw::new(table, field, sys::DPDF_DTYPE_SPAN_F64).map(SpanColumn)
    }
}

// One table type per kind: the generic accessors, then one typed accessor per field, named as
// the field (spec §8). Read-only: `Send + Sync`; clone = retain.
macro_rules! table {
    ($(#[$doc:meta])* $name:ident { $($field:ident: $t:ty),* $(,)? }) => {
        $(#[$doc])*
        #[derive(Clone)]
        pub struct $name(Handle<sys::dpdf_table_t>);

        unsafe impl Send for $name {}
        unsafe impl Sync for $name {}

        impl $name {
            pub fn len(&self) -> usize {
                table_len(&self.0)
            }

            pub fn is_empty(&self) -> bool {
                self.len() == 0
            }

            /// A scalar field by name; `InvalidArgument` for an unknown field or another dtype.
            pub fn column<T: Element>(&self, field: &str) -> Result<Column<T>> {
                Field::open(&self.0, field)
            }

            /// A SPAN_UTF8 field by name; `InvalidArgument` for an unknown field or another dtype.
            pub fn text_column(&self, field: &str) -> Result<TextColumn> {
                Field::open(&self.0, field)
            }

            /// A SPAN_F64 field by name; `InvalidArgument` for an unknown field or another dtype.
            pub fn span_column(&self, field: &str) -> Result<SpanColumn> {
                Field::open(&self.0, field)
            }

            $(
                pub fn $field(&self) -> Result<$t> {
                    Field::open(&self.0, stringify!($field))
                }
            )*
        }
    };
}
pub(crate) use table;

table! {
    /// A cell table (spec §8.1).
    CellTable {
        r_x0: Column<f64>, r_y0: Column<f64>, r_x1: Column<f64>, r_y1: Column<f64>,
        r_x2: Column<f64>, r_y2: Column<f64>, r_x3: Column<f64>, r_y3: Column<f64>,
        x0: Column<f64>, y0: Column<f64>, x1: Column<f64>, y1: Column<f64>,
        rendering_mode: Column<i32>, left_to_right: Column<u8>, text: TextColumn,
        space_width: Column<f64>, font_name: TextColumn, font_key: TextColumn,
        widget: Column<u8>, has_clip_bbox: Column<u8>,
        clip_x0: Column<f64>, clip_y0: Column<f64>, clip_x1: Column<f64>, clip_y1: Column<f64>,
        mcid: Column<i32>, artifact_type: TextColumn, artifact_subtype: TextColumn,
        visibility: Column<i32>,
    }
}

table! {
    /// The shape table, one row per flattened subpath (spec §8.2). The bounds `x0` … `y1` are
    /// contiguous.
    ShapeTable {
        x: SpanColumn, y: SpanColumn,
        x0: Column<f64>, y0: Column<f64>, x1: Column<f64>, y1: Column<f64>,
        has_graphics_state: Column<u8>, line_width: Column<f64>, miter_limit: Column<f64>,
        line_cap: Column<i32>, line_join: Column<i32>, dash_phase: Column<f64>,
        dash_array: SpanColumn, flatness: Column<f64>,
        rgb_stroking_r: Column<i32>, rgb_stroking_g: Column<i32>, rgb_stroking_b: Column<i32>,
        rgb_filling_r: Column<i32>, rgb_filling_g: Column<i32>, rgb_filling_b: Column<i32>,
    }
}

table! {
    /// The image placements of a page, visible or not (spec §8.3).
    ImageTable {
        x0: Column<f64>, y0: Column<f64>, x1: Column<f64>, y1: Column<f64>,
        is_visible: Column<u8>, has_visible_bbox: Column<u8>,
        visible_x0: Column<f64>, visible_y0: Column<f64>,
        visible_x1: Column<f64>, visible_y1: Column<f64>,
        image_width: Column<i32>, image_height: Column<i32>,
    }
}

table! {
    /// The widget annotations of a page (spec §8.4).
    WidgetTable {
        x0: Column<f64>, y0: Column<f64>, x1: Column<f64>, y1: Column<f64>,
        text: TextColumn, description: TextColumn, field_name: TextColumn,
        field_type: TextColumn, field_flags: Column<i32>, appearance_state: TextColumn,
        annotation: Column<i32>,
    }
}

table! {
    /// The URI links of a page (spec §8.5).
    LinkTable {
        x0: Column<f64>, y0: Column<f64>, x1: Column<f64>, y1: Column<f64>, uri: TextColumn,
        annotation: Column<i32>,
    }
}

table! {
    /// One row per dictionary of the page's `/Annots` (spec §8.13): `index` its position, `rect_*`
    /// the `/Rect` in PDF user space as stored (not ordered; NaN where missing or not a number),
    /// `x0` … `y1` the same rect in the page frame, ordered (NaN with no rect).
    AnnotationTable {
        index: Column<i32>, subtype: TextColumn,
        rect_x0: Column<f64>, rect_y0: Column<f64>, rect_x1: Column<f64>, rect_y1: Column<f64>,
        x0: Column<f64>, y0: Column<f64>, x1: Column<f64>, y1: Column<f64>,
    }
}

table! {
    /// The decode timings of a page, sorted by step (spec §8.6).
    TimingTable { step: TextColumn, seconds: Column<f64> }
}

table! {
    /// Boxes from [`Page::shape_lines`] and [`Page::connected_shape_bounds`]; contiguous columns
    /// owned by the table.
    ///
    /// ```compile_fail,E0716
    /// # fn f(page: &docling_pdf::Page) -> docling_pdf::Result<()> {
    /// // borrowed from a temporary column: does not compile
    /// let x0 = page.connected_shape_bounds(0.0)?.x0()?.as_slice();
    /// println!("{x0:?}");
    /// # Ok(()) }
    /// ```
    BoxTable { x0: Column<f64>, y0: Column<f64>, x1: Column<f64>, y1: Column<f64> }
}

// ---- image ------------------------------------------------------------------------

#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
#[non_exhaustive]
#[repr(i32)]
pub enum PixelFormat {
    /// 8-bit RGBA, straight alpha, rows top to bottom, `stride = width * 4`.
    Rgba8 = sys::DPDF_PIXEL_RGBA8,
    /// A value newer than this crate (Q94: output value sets may grow within a 0.x minor and within
    /// ABI 1): the C number.
    Unrecognized(i32),
}

impl PixelFormat {
    fn from_code(code: i32) -> PixelFormat {
        match code {
            sys::DPDF_PIXEL_RGBA8 => PixelFormat::Rgba8,
            other => PixelFormat::Unrecognized(other),
        }
    }

    /// The C number (`DPDF_PIXEL_*`).
    pub fn code(self) -> i32 {
        match self {
            PixelFormat::Rgba8 => sys::DPDF_PIXEL_RGBA8,
            PixelFormat::Unrecognized(code) => code,
        }
    }
}

/// How [`Page::render_with`] and an eager render ([`DecodeOptions::eager`](crate::DecodeOptions))
/// render (spec §7); `Default` is the C defaults, and unset geometry renders at scale 1. The
/// values are checked when the config is used.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct RenderConfig {
    /// Multiples of 72 ppi, finite and `> 0`; not with a canvas size.
    pub scale: Option<f64>,
    /// The canvas in pixels; 0 derives that side from the other and the page's aspect.
    pub canvas_width: i32,
    pub canvas_height: i32,
    /// The region to keep, a box in the page frame: the whole page is rendered, then cut.
    pub crop: Option<Rect>,
    pub format: PixelFormat,
    pub render_text: bool,
    pub render_shapes: bool,
    pub render_shadings: bool,
    pub render_non_rect_clip_masks: bool,
    pub render_soft_masks: bool,
    /// Device pixels, finite, `>= 0`.
    pub min_stroke_width: f64,
    pub resolve_fonts: bool,
    pub use_embedded_fonts: bool,
    /// In `[0, 1]`.
    pub font_similarity_cutoff: f64,
    pub fit_glyph_bbox_to_target: bool,
    pub draw_text_bbox: bool,
    pub draw_text_basepoint: bool,
    pub display_widgets: bool,
    /// Each channel in `[0, 255]`.
    pub color_widgets: [i32; 3],
    /// The most glyph boxes the render's cache keeps, `>= 0` (0: no cache); the cache reserves
    /// room for them when a render starts, so a value too large to reserve fails the render.
    pub glyph_bbox_cache_capacity: i64,
}

impl Default for RenderConfig {
    fn default() -> Self {
        RenderConfig {
            scale: None,
            canvas_width: 0,
            canvas_height: 0,
            crop: None,
            format: PixelFormat::Rgba8,
            render_text: true,
            render_shapes: true,
            render_shadings: true,
            render_non_rect_clip_masks: true,
            render_soft_masks: true,
            min_stroke_width: 1.0,
            resolve_fonts: true,
            use_embedded_fonts: true,
            font_similarity_cutoff: 0.75,
            fit_glyph_bbox_to_target: false,
            draw_text_bbox: false,
            draw_text_basepoint: false,
            display_widgets: false,
            color_widgets: [0x00, 0x99, 0xFF],
            glyph_bbox_cache_capacity: 65536,
        }
    }
}

pub(crate) struct CRenderConfig(pub(crate) *mut sys::dpdf_render_config_t);

impl Drop for CRenderConfig {
    fn drop(&mut self) {
        unsafe { sys::dpdf_render_config_release(self.0) }
    }
}

impl RenderConfig {
    /// The C config with every setter called.
    pub(crate) fn to_c(self) -> Result<CRenderConfig> {
        let mut out = std::ptr::null_mut();
        call(|err| unsafe { sys::dpdf_render_config_create(&mut out, err) })?;
        let c = CRenderConfig(out);
        if let Some(scale) = self.scale {
            call(|err| unsafe { sys::dpdf_render_config_set_scale(c.0, scale, err) })?;
        }
        call(|err| unsafe {
            sys::dpdf_render_config_set_canvas_size(c.0, self.canvas_width, self.canvas_height, err)
        })?;
        if let Some(r) = self.crop {
            call(|err| unsafe {
                sys::dpdf_render_config_set_crop(c.0, r.x0, r.y0, r.x1, r.y1, err)
            })?;
        }
        call(|err| unsafe { sys::dpdf_render_config_set_format(c.0, self.format.code(), err) })?;
        type SetBool = unsafe extern "C" fn(
            *mut sys::dpdf_render_config_t,
            bool,
            *mut *mut sys::dpdf_error_t,
        ) -> sys::dpdf_status;
        let flags: [(SetBool, bool); 11] = [
            (sys::dpdf_render_config_set_render_text, self.render_text),
            (
                sys::dpdf_render_config_set_render_shapes,
                self.render_shapes,
            ),
            (
                sys::dpdf_render_config_set_render_shadings,
                self.render_shadings,
            ),
            (
                sys::dpdf_render_config_set_render_non_rect_clip_masks,
                self.render_non_rect_clip_masks,
            ),
            (
                sys::dpdf_render_config_set_render_soft_masks,
                self.render_soft_masks,
            ),
            (
                sys::dpdf_render_config_set_resolve_fonts,
                self.resolve_fonts,
            ),
            (
                sys::dpdf_render_config_set_use_embedded_fonts,
                self.use_embedded_fonts,
            ),
            (
                sys::dpdf_render_config_set_fit_glyph_bbox_to_target,
                self.fit_glyph_bbox_to_target,
            ),
            (
                sys::dpdf_render_config_set_draw_text_bbox,
                self.draw_text_bbox,
            ),
            (
                sys::dpdf_render_config_set_draw_text_basepoint,
                self.draw_text_basepoint,
            ),
            (
                sys::dpdf_render_config_set_display_widgets,
                self.display_widgets,
            ),
        ];
        for (set, value) in flags {
            call(|err| unsafe { set(c.0, value, err) })?;
        }
        call(|err| unsafe {
            sys::dpdf_render_config_set_min_stroke_width(c.0, self.min_stroke_width, err)
        })?;
        call(|err| unsafe {
            sys::dpdf_render_config_set_font_similarity_cutoff(
                c.0,
                self.font_similarity_cutoff,
                err,
            )
        })?;
        let [r, g, b] = self.color_widgets;
        call(|err| unsafe { sys::dpdf_render_config_set_color_widgets(c.0, r, g, b, err) })?;
        call(|err| unsafe {
            sys::dpdf_render_config_set_glyph_bbox_cache_capacity(
                c.0,
                self.glyph_bbox_cache_capacity,
                err,
            )
        })?;
        Ok(c)
    }
}

/// A rendered page, independent of its page (spec §9). `Send + Sync`; clone = retain.
#[derive(Clone)]
pub struct Image(Handle<sys::dpdf_image_t>);

unsafe impl Send for Image {}
unsafe impl Sync for Image {}

impl Image {
    fn info(&self) -> (i32, i32, i64, i32) {
        let (mut w, mut h, mut stride, mut format) = (0, 0, 0, 0);
        unsafe { sys::dpdf_image_info(self.0.as_ptr(), &mut w, &mut h, &mut stride, &mut format) };
        (w, h, stride, format)
    }

    pub fn width(&self) -> i32 {
        self.info().0
    }

    pub fn height(&self) -> i32 {
        self.info().1
    }

    /// Bytes per row.
    pub fn stride(&self) -> i64 {
        self.info().2
    }

    pub fn format(&self) -> PixelFormat {
        PixelFormat::from_code(self.info().3)
    }

    /// `stride * height` bytes, borrowed from the image.
    ///
    /// ```compile_fail,E0716
    /// # fn f(page: &docling_pdf::Page) -> docling_pdf::Result<()> {
    /// let pixels = page.render(1.0)?.pixels(); // borrowed from a temporary image
    /// println!("{}", pixels.len());
    /// # Ok(()) }
    /// ```
    pub fn pixels(&self) -> &[u8] {
        let (mut data, mut size) = (std::ptr::null(), 0);
        unsafe { sys::dpdf_image_pixels(self.0.as_ptr(), &mut data, &mut size) };
        if size == 0 {
            &[]
        } else {
            unsafe { slice::from_raw_parts(data, size) }
        }
    }
}

// ---- encoded image ------------------------------------------------------------------

/// What [`EncodedImage::bytes`] are (spec §9).
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
#[non_exhaustive]
#[repr(i32)]
pub enum ImageFormat {
    Jpeg = sys::DPDF_IMAGE_FORMAT_JPEG,
    Jpx = sys::DPDF_IMAGE_FORMAT_JPX,
    Jbig2 = sys::DPDF_IMAGE_FORMAT_JBIG2,
    Ccitt = sys::DPDF_IMAGE_FORMAT_CCITT,
    /// The defiltered samples.
    Raw = sys::DPDF_IMAGE_FORMAT_RAW,
    /// A value newer than this crate (Q94: output value sets may grow within a 0.x minor and within
    /// ABI 1): the C number.
    Unrecognized(i32),
}

impl ImageFormat {
    fn from_code(code: i32) -> ImageFormat {
        match code {
            sys::DPDF_IMAGE_FORMAT_JPEG => ImageFormat::Jpeg,
            sys::DPDF_IMAGE_FORMAT_JPX => ImageFormat::Jpx,
            sys::DPDF_IMAGE_FORMAT_JBIG2 => ImageFormat::Jbig2,
            sys::DPDF_IMAGE_FORMAT_CCITT => ImageFormat::Ccitt,
            sys::DPDF_IMAGE_FORMAT_RAW => ImageFormat::Raw,
            other => ImageFormat::Unrecognized(other),
        }
    }
}

/// The colour space of an [`EncodedImage`] (spec §9).
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
#[non_exhaustive]
#[repr(i32)]
pub enum ColorModel {
    Gray = sys::DPDF_COLOR_MODEL_GRAY,
    Rgb = sys::DPDF_COLOR_MODEL_RGB,
    Cmyk = sys::DPDF_COLOR_MODEL_CMYK,
    /// An image mask.
    Bilevel = sys::DPDF_COLOR_MODEL_BILEVEL,
    /// `/Indexed`, `/Lab`, `/Separation`, ...
    Other = sys::DPDF_COLOR_MODEL_OTHER,
    /// A value newer than this crate (Q94: output value sets may grow within a 0.x minor and within
    /// ABI 1): the C number.
    Unrecognized(i32),
}

impl ColorModel {
    fn from_code(code: i32) -> ColorModel {
        match code {
            sys::DPDF_COLOR_MODEL_GRAY => ColorModel::Gray,
            sys::DPDF_COLOR_MODEL_RGB => ColorModel::Rgb,
            sys::DPDF_COLOR_MODEL_CMYK => ColorModel::Cmyk,
            sys::DPDF_COLOR_MODEL_BILEVEL => ColorModel::Bilevel,
            sys::DPDF_COLOR_MODEL_OTHER => ColorModel::Other,
            other => ColorModel::Unrecognized(other),
        }
    }
}

/// One image placement's bytes ([`Page::encoded_image`]), owned by the image, so independent of
/// its page. `Send + Sync`; clone = retain.
#[derive(Clone)]
pub struct EncodedImage(Handle<sys::dpdf_encoded_image_t>);

// Immutable once built (spec §1.4).
unsafe impl Send for EncodedImage {}
unsafe impl Sync for EncodedImage {}

struct EncodedInfo {
    format: i32,
    color_model: i32,
    width: i32,
    height: i32,
    bits_per_component: i32,
    bbox: Rect,
}

impl EncodedImage {
    fn info(&self) -> EncodedInfo {
        let mut i = EncodedInfo {
            format: 0,
            color_model: 0,
            width: 0,
            height: 0,
            bits_per_component: 0,
            bbox: Rect::default(),
        };
        let b = &mut i.bbox;
        unsafe {
            sys::dpdf_encoded_image_info(
                self.0.as_ptr(),
                &mut i.format,
                &mut i.color_model,
                &mut i.width,
                &mut i.height,
                &mut i.bits_per_component,
                &mut b.x0,
                &mut b.y0,
                &mut b.x1,
                &mut b.y1,
            )
        };
        i
    }

    pub fn format(&self) -> ImageFormat {
        ImageFormat::from_code(self.info().format)
    }

    pub fn color_model(&self) -> ColorModel {
        ColorModel::from_code(self.info().color_model)
    }

    /// The size in samples (`/Width`).
    pub fn width(&self) -> i32 {
        self.info().width
    }

    pub fn height(&self) -> i32 {
        self.info().height
    }

    pub fn bits_per_component(&self) -> i32 {
        self.info().bits_per_component
    }

    /// The placement, the `IMAGES` row's `x0` ... `y1` (C++ and Python `box`, a Rust keyword).
    pub fn bbox(&self) -> Rect {
        self.info().bbox
    }

    /// The resource name the page draws the image under (`"/Im1"`; Python's `PdfImage.name`,
    /// 4f.1), a copy (the library fixes a name's bytes into valid UTF-8, spec §9).
    pub fn name(&self) -> String {
        let mut span = sys::dpdf_span_t {
            data: std::ptr::null(),
            length: 0,
        };
        // SAFETY: a live image and an out-variable; it cannot fail on them.
        unsafe { sys::dpdf_encoded_image_name(self.0.as_ptr(), &mut span) };
        if span.length == 0 {
            return String::new();
        }
        // SAFETY: the span points at `length` bytes owned by the image, which `&self` retains.
        let bytes = unsafe { slice::from_raw_parts(span.data.cast::<u8>(), span.length as usize) };
        String::from_utf8_lossy(bytes).into_owned()
    }

    /// The bytes, borrowed from the image; empty when no bytes could be made.
    ///
    /// ```compile_fail,E0716
    /// # fn f(page: &docling_pdf::Page) -> docling_pdf::Result<()> {
    /// let bytes = page.encoded_image(0)?.bytes(); // borrowed from a temporary image
    /// println!("{}", bytes.len());
    /// # Ok(()) }
    /// ```
    pub fn bytes(&self) -> &[u8] {
        let (mut data, mut size) = (std::ptr::null(), 0);
        unsafe { sys::dpdf_encoded_image_bytes(self.0.as_ptr(), &mut data, &mut size) };
        if size == 0 {
            &[]
        } else {
            unsafe { slice::from_raw_parts(data, size) }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_newer_output_value_keeps_its_number() {
        assert_eq!(PixelFormat::from_code(99), PixelFormat::Unrecognized(99));
        assert_eq!(PixelFormat::Unrecognized(99).code(), 99);
        assert_eq!(
            PixelFormat::from_code(sys::DPDF_PIXEL_RGBA8),
            PixelFormat::Rgba8
        );
        assert_eq!(ImageFormat::from_code(99), ImageFormat::Unrecognized(99));
        assert_eq!(ColorModel::from_code(99), ColorModel::Unrecognized(99));
    }
}
