use crate::c_string;
use crate::error::{call, Error, ErrorKind, Result};
use crate::handle::Handle;
use docling_pdf_sys as sys;
use std::fmt;
use std::marker::PhantomData;
use std::mem::{align_of, size_of};
use std::ops::BitOr;
use std::slice;

/// The cell tables of a page.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
#[repr(i32)]
pub enum CellKind {
    CharCells = sys::DPDF_TABLE_CHAR_CELLS,
    WordCells = sys::DPDF_TABLE_WORD_CELLS,
    LineCells = sys::DPDF_TABLE_LINE_CELLS,
}

/// A box in the cell frame.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Rect {
    pub x0: f64,
    pub y0: f64,
    pub x1: f64,
    pub y1: f64,
}

/// A page's boxes, in the frame they are stored in (after `/Rotate`), and its cell frame (spec §7).
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Geometry {
    pub media: Rect,
    pub crop: Rect,
    pub bleed: Rect,
    pub trim: Rect,
    pub art: Rect,
    /// The cell frame's size (the `page_boundary` box, the crop box by default, after `/Rotate`).
    pub width: f64,
    pub height: f64,
    /// The `/Rotate` the decoder applied: 0, 90, 180 or 270.
    pub rotation: i32,
    /// `/UserUnit`, 1 when absent.
    pub user_unit: f64,
}

/// [`Page::text`]'s modes.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
#[repr(i32)]
pub enum TextMode {
    /// The line cells' text, joined by `\n`.
    Plain = sys::DPDF_TEXT_PLAIN,
    /// The word cells on a character grid that keeps columns, indentation and blank lines.
    Layout = sys::DPDF_TEXT_LAYOUT,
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

/// A parsed page (spec §7). `Send` but neither `Sync` nor `Clone`: one page is used by one thread
/// at a time until the closure audit (4c) certifies more (L62 (b)). Its tables and images are
/// independent of it.
pub struct Page(pub(crate) Handle<sys::dpdf_page_t>);

unsafe impl Send for Page {}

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

    /// Renders now, `scale` in multiples of 72 ppi; needs a renderable page.
    pub fn render(&self, scale: f64) -> Result<Image> {
        Handle::create(|out, err| unsafe {
            sys::dpdf_page_render(self.0.as_ptr(), scale, out, err)
        })
        .map(Image)
    }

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

fn table_len(table: &Handle<sys::dpdf_table_t>) -> usize {
    let mut n = 0;
    unsafe { sys::dpdf_table_row_count(table.as_ptr(), &mut n) };
    n as usize
}

/// A scalar column (`f64`, `i32`, `u8`): row `i` is `stride` bytes after row `i - 1`, over the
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
trait Field: Sized {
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
    }
}

table! {
    /// The URI links of a page (spec §8.5).
    LinkTable {
        x0: Column<f64>, y0: Column<f64>, x1: Column<f64>, y1: Column<f64>, uri: TextColumn,
    }
}

table! {
    /// The decode timings of a page, sorted by key (spec §8.6).
    TimingTable { key: TextColumn, seconds: Column<f64> }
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
pub enum PixelFormat {
    /// 8-bit RGBA, straight alpha, rows top to bottom, `stride = width * 4`.
    Rgba8,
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
        match self.info().3 {
            sys::DPDF_PIXEL_RGBA8 => PixelFormat::Rgba8,
            other => panic!("pixel format {other} is newer than this crate"), // ABI 0 cannot tell
        }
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
