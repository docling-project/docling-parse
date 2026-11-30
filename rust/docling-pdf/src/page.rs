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

/// A column of `f64` point lists (the shape `x` and `y`), borrowed from the column. Retains its
/// table.
#[derive(Clone)]
pub struct SpanColumn(Raw);

impl SpanColumn {
    pub fn len(&self) -> usize {
        self.0.len
    }

    pub fn is_empty(&self) -> bool {
        self.0.len == 0
    }

    pub fn get(&self, i: usize) -> Option<&[f64]> {
        (i < self.0.len).then(|| unsafe { self.0.span::<f64>(i) })
    }

    pub fn iter(&self) -> impl Iterator<Item = &[f64]> + '_ {
        (0..self.0.len).map(move |i| unsafe { self.0.span::<f64>(i) })
    }
}

/// A cell table (spec §8.1). Read-only: `Send + Sync`; clone = retain.
#[derive(Clone)]
pub struct CellTable(Handle<sys::dpdf_table_t>);

unsafe impl Send for CellTable {}
unsafe impl Sync for CellTable {}

macro_rules! fields {
    ($($name:ident: $t:ty),*) => {$(
        pub fn $name(&self) -> Result<Column<$t>> {
            self.column(stringify!($name))
        }
    )*};
}

impl CellTable {
    pub fn len(&self) -> usize {
        table_len(&self.0)
    }

    pub fn is_empty(&self) -> bool {
        self.len() == 0
    }

    /// A scalar field by name; `InvalidArgument` for an unknown field or another dtype.
    pub fn column<T: Element>(&self, field: &str) -> Result<Column<T>> {
        Ok(Column {
            raw: Raw::new(&self.0, field, T::DTYPE)?,
            _t: PhantomData,
        })
    }

    fields!(r_x0: f64, r_y0: f64, r_x1: f64, r_y1: f64, r_x2: f64, r_y2: f64, r_x3: f64, r_y3: f64,
            rendering_mode: i32, left_to_right: u8);

    pub fn text(&self) -> Result<TextColumn> {
        Raw::new(&self.0, "text", sys::DPDF_DTYPE_SPAN_UTF8).map(TextColumn)
    }
}

/// The shape table, one row per flattened subpath (spec §8.2). `Send + Sync`; clone = retain.
#[derive(Clone)]
pub struct ShapeTable(Handle<sys::dpdf_table_t>);

unsafe impl Send for ShapeTable {}
unsafe impl Sync for ShapeTable {}

impl ShapeTable {
    pub fn len(&self) -> usize {
        table_len(&self.0)
    }

    pub fn is_empty(&self) -> bool {
        self.len() == 0
    }

    /// A scalar field by name (shapes have none yet: `InvalidArgument`).
    pub fn column<T: Element>(&self, field: &str) -> Result<Column<T>> {
        Ok(Column {
            raw: Raw::new(&self.0, field, T::DTYPE)?,
            _t: PhantomData,
        })
    }

    pub fn x(&self) -> Result<SpanColumn> {
        Raw::new(&self.0, "x", sys::DPDF_DTYPE_SPAN_F64).map(SpanColumn)
    }

    pub fn y(&self) -> Result<SpanColumn> {
        Raw::new(&self.0, "y", sys::DPDF_DTYPE_SPAN_F64).map(SpanColumn)
    }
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
