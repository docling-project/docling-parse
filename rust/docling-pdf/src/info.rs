use crate::error::{call, Result};
use crate::handle::Handle;
use crate::page::{table, table_len, Column, Element, Field, SpanColumn, TextColumn};
use docling_pdf_sys as sys;
use std::slice;

/// How a destination positions its page (spec §8.7); the `kind` columns hold these codes.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
#[repr(i32)]
pub enum DestinationKind {
    /// No destination array.
    None = sys::DPDF_DESTINATION_NONE,
    Xyz = sys::DPDF_DESTINATION_XYZ,
    Fit = sys::DPDF_DESTINATION_FIT,
    FitH = sys::DPDF_DESTINATION_FIT_H,
    FitV = sys::DPDF_DESTINATION_FIT_V,
    FitR = sys::DPDF_DESTINATION_FIT_R,
    FitB = sys::DPDF_DESTINATION_FIT_B,
    FitBh = sys::DPDF_DESTINATION_FIT_BH,
    FitBv = sys::DPDF_DESTINATION_FIT_BV,
    /// A kind name this reader does not know, or none.
    Unknown = sys::DPDF_DESTINATION_UNKNOWN,
}

impl TryFrom<i32> for DestinationKind {
    /// The code, when it is none of the kinds.
    type Error = i32;

    fn try_from(code: i32) -> std::result::Result<Self, i32> {
        Ok(match code {
            sys::DPDF_DESTINATION_NONE => DestinationKind::None,
            sys::DPDF_DESTINATION_XYZ => DestinationKind::Xyz,
            sys::DPDF_DESTINATION_FIT => DestinationKind::Fit,
            sys::DPDF_DESTINATION_FIT_H => DestinationKind::FitH,
            sys::DPDF_DESTINATION_FIT_V => DestinationKind::FitV,
            sys::DPDF_DESTINATION_FIT_R => DestinationKind::FitR,
            sys::DPDF_DESTINATION_FIT_B => DestinationKind::FitB,
            sys::DPDF_DESTINATION_FIT_BH => DestinationKind::FitBh,
            sys::DPDF_DESTINATION_FIT_BV => DestinationKind::FitBv,
            sys::DPDF_DESTINATION_UNKNOWN => DestinationKind::Unknown,
            other => return Err(other),
        })
    }
}

/// How an encrypted document's streams, strings and embedded files are encrypted (spec §5.1).
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
#[non_exhaustive]
#[repr(i32)]
pub enum EncryptionMethod {
    None = sys::DPDF_CRYPT_NONE,
    Rc4 = sys::DPDF_CRYPT_RC4,
    /// AES-128.
    Aes = sys::DPDF_CRYPT_AES,
    /// AES-256.
    Aesv3 = sys::DPDF_CRYPT_AESV3,
    Unknown = sys::DPDF_CRYPT_UNKNOWN,
    /// A value newer than this crate (Q94: output value sets may grow within a 0.x minor and within
    /// ABI 1): the C number.
    Unrecognized(i32),
}

impl EncryptionMethod {
    fn from_code(code: i32) -> EncryptionMethod {
        match code {
            sys::DPDF_CRYPT_NONE => EncryptionMethod::None,
            sys::DPDF_CRYPT_RC4 => EncryptionMethod::Rc4,
            sys::DPDF_CRYPT_AES => EncryptionMethod::Aes,
            sys::DPDF_CRYPT_AESV3 => EncryptionMethod::Aesv3,
            sys::DPDF_CRYPT_UNKNOWN => EncryptionMethod::Unknown,
            other => EncryptionMethod::Unrecognized(other),
        }
    }

    /// The C number (`DPDF_CRYPT_*`).
    pub fn code(self) -> i32 {
        match self {
            EncryptionMethod::None => sys::DPDF_CRYPT_NONE,
            EncryptionMethod::Rc4 => sys::DPDF_CRYPT_RC4,
            EncryptionMethod::Aes => sys::DPDF_CRYPT_AES,
            EncryptionMethod::Aesv3 => sys::DPDF_CRYPT_AESV3,
            EncryptionMethod::Unknown => sys::DPDF_CRYPT_UNKNOWN,
            EncryptionMethod::Unrecognized(code) => code,
        }
    }
}

/// The `/Encrypt` parameters as stored (b9); all zero and `None` when not encrypted.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
pub struct Encryption {
    pub encrypted: bool,
    /// `/R`.
    pub revision: i32,
    /// `/V`.
    pub version: i32,
    /// `/P`, the raw signed flag word.
    pub permissions: i32,
    pub stream_method: EncryptionMethod,
    pub string_method: EncryptionMethod,
    pub file_method: EncryptionMethod,
}

/// [`Parser::document_info`](crate::Parser::document_info): a snapshot of one document's
/// document-level data (spec §5.1), built on the call. It owns its strings and rows, so it
/// outlives the document, the run, the parser and the source. Immutable: `Send + Sync`;
/// clone = retain.
#[derive(Clone)]
pub struct DocumentInfo(pub(crate) Handle<sys::dpdf_document_info_t>);

// Read-only once built (spec §1.4).
unsafe impl Send for DocumentInfo {}
unsafe impl Sync for DocumentInfo {}

// A span owned by the info, as a copy; the library gives valid UTF-8 (spec §5.1).
fn copy(span: sys::dpdf_span_t) -> String {
    if span.length == 0 {
        return String::new();
    }
    let bytes = unsafe { slice::from_raw_parts(span.data.cast::<u8>(), span.length as usize) };
    String::from_utf8_lossy(bytes).into_owned()
}

fn no_span() -> sys::dpdf_span_t {
    sys::dpdf_span_t {
        data: std::ptr::null(),
        length: 0,
    }
}

impl DocumentInfo {
    fn text(
        &self,
        read: unsafe extern "C" fn(
            *const sys::dpdf_document_info_t,
            *mut bool,
            *mut sys::dpdf_span_t,
        ) -> sys::dpdf_status,
    ) -> Option<String> {
        let (mut has, mut span) = (false, no_span());
        unsafe { read(self.0.as_ptr(), &mut has, &mut span) };
        has.then(|| copy(span))
    }

    /// The catalog's `/Lang` (a copy), or `None`; an empty `/Lang ()` is `Some("")`.
    pub fn language(&self) -> Option<String> {
        self.text(sys::dpdf_document_info_language)
    }

    /// The raw XMP packet (L87), borrowed from the info, or `None` without a `/Metadata` stream.
    ///
    /// ```compile_fail,E0716
    /// # fn f(parser: &docling_pdf::Parser, doc: docling_pdf::DocumentId) -> docling_pdf::Result<()> {
    /// let xmp = parser.document_info(doc)?.xmp(); // borrowed from a temporary info
    /// println!("{xmp:?}");
    /// # Ok(()) }
    /// ```
    pub fn xmp(&self) -> Option<&[u8]> {
        let (mut has, mut data, mut size) = (false, std::ptr::null(), 0);
        unsafe { sys::dpdf_document_info_xmp(self.0.as_ptr(), &mut has, &mut data, &mut size) };
        match (has, size) {
            (false, _) => None,
            (true, 0) => Some(&[]),
            (true, _) => Some(unsafe { slice::from_raw_parts(data, size) }),
        }
    }

    /// The XMP packet as text (4f.1, b6; a copy), decoded as today's Python `_decode_xmp` (by
    /// its BOM, else its XML declaration, else UTF-8; an invalid sequence reads as U+FFFD), or
    /// `None` without a `/Metadata` stream.
    pub fn xmp_text(&self) -> Option<String> {
        self.text(sys::dpdf_document_info_xmp_text)
    }

    /// `/MarkInfo /Marked` of a document with a structure tree; `false` without one.
    pub fn marked(&self) -> bool {
        let mut marked = false;
        unsafe { sys::dpdf_document_info_marked(self.0.as_ptr(), &mut marked) };
        marked
    }

    fn version(&self) -> (String, i32) {
        let (mut span, mut level) = (no_span(), 0);
        unsafe { sys::dpdf_document_info_version(self.0.as_ptr(), &mut span, &mut level) };
        (copy(span), level)
    }

    /// The header's version (`"1.7"`).
    pub fn pdf_version(&self) -> String {
        self.version().0
    }

    /// The Adobe extension level; 0 when none.
    pub fn extension_level(&self) -> i32 {
        self.version().1
    }

    pub fn encryption(&self) -> Encryption {
        let (mut encrypted, mut revision, mut version, mut permissions) = (false, 0, 0, 0);
        let mut m = [0; 3];
        unsafe {
            sys::dpdf_document_info_encryption(
                self.0.as_ptr(),
                &mut encrypted,
                &mut revision,
                &mut version,
                &mut permissions,
                &mut m[0],
                &mut m[1],
                &mut m[2],
            )
        };
        Encryption {
            encrypted,
            revision,
            version,
            permissions,
            stream_method: EncryptionMethod::from_code(m[0]),
            string_method: EncryptionMethod::from_code(m[1]),
            file_method: EncryptionMethod::from_code(m[2]),
        }
    }

    /// The label of the 1-based `page` (a copy); `InvalidArgument` outside `1..=page count`.
    pub fn page_label(&self, page: i32) -> Result<String> {
        let mut span = no_span();
        call(|err| unsafe {
            sys::dpdf_document_info_page_label(self.0.as_ptr(), page, &mut span, err)
        })?;
        Ok(copy(span))
    }

    /// The catalog's `/PageLayout` name with its slash (`"/OneColumn"`), or `None`.
    pub fn page_layout(&self) -> Option<String> {
        self.text(sys::dpdf_document_info_page_layout)
    }

    /// The catalog's `/PageMode` name with its slash (`"/UseOutlines"`), or `None`.
    pub fn page_mode(&self) -> Option<String> {
        self.text(sys::dpdf_document_info_page_mode)
    }

    /// `/ViewerPreferences` as compact JSON text, or `None`.
    pub fn viewer_preferences(&self) -> Option<String> {
        self.text(sys::dpdf_document_info_viewer_preferences)
    }

    /// The structure tree as compact JSON text in the legacy `get_structure` shape, or `None`.
    pub fn structure_tree(&self) -> Option<String> {
        self.text(sys::dpdf_document_info_structure_tree)
    }

    fn table(&self, kind: i32) -> Result<Handle<sys::dpdf_table_t>> {
        Handle::create(|out, err| unsafe {
            sys::dpdf_document_info_table(self.0.as_ptr(), kind, out, err)
        })
    }

    pub fn outline(&self) -> Result<OutlineTable> {
        self.table(sys::DPDF_TABLE_OUTLINE).map(OutlineTable)
    }

    pub fn info(&self) -> Result<InfoTable> {
        self.table(sys::DPDF_TABLE_INFO).map(InfoTable)
    }

    pub fn named_destinations(&self) -> Result<NamedDestinationTable> {
        self.table(sys::DPDF_TABLE_NAMED_DESTINATIONS)
            .map(NamedDestinationTable)
    }

    pub fn open_destination(&self) -> Result<OpenDestinationTable> {
        self.table(sys::DPDF_TABLE_OPEN_DESTINATION)
            .map(OpenDestinationTable)
    }

    pub fn attachments(&self) -> Result<AttachmentTable> {
        self.table(sys::DPDF_TABLE_ATTACHMENTS).map(AttachmentTable)
    }

    pub fn scripts(&self) -> Result<ScriptTable> {
        self.table(sys::DPDF_TABLE_SCRIPTS).map(ScriptTable)
    }
}

// The destination record (b6) of OutlineTable, NamedDestinationTable and OpenDestinationTable is
// spelled out in each: `table!` takes its fields literally. `kind` holds `DestinationKind` codes;
// `x`, `y` are in the page frame on the target page's crop box (L202), `arguments` as stored, in PDF
// user space.

table! {
    /// The outline, one row per item, depth-first (spec §8.7); `x`, `y` in the page frame on the
    /// target page's crop box, `arguments` in PDF user space.
    OutlineTable {
        title: TextColumn, level: Column<i32>,
        has_page: Column<u8>, page: Column<i32>, kind: Column<i32>, has_point: Column<u8>,
        x: Column<f64>, y: Column<f64>, page_width: Column<f64>, page_height: Column<f64>,
        arguments: SpanColumn,
        url: TextColumn, open: Column<u8>, object: Column<i32>,
    }
}

table! {
    /// The `/Info` string entries, sorted by key (spec §8.8).
    InfoTable { key: TextColumn, value: TextColumn }
}

table! {
    /// The named destinations, sorted by name (spec §8.9); `x`, `y` in the page frame on the crop
    /// box, `arguments` in PDF user space.
    NamedDestinationTable {
        name: TextColumn,
        has_page: Column<u8>, page: Column<i32>, kind: Column<i32>, has_point: Column<u8>,
        x: Column<f64>, y: Column<f64>, page_width: Column<f64>, page_height: Column<f64>,
        arguments: SpanColumn,
    }
}

table! {
    /// The open destination: no row, or one (spec §8.10); `x`, `y` in the page frame on the crop
    /// box, `arguments` in PDF user space.
    OpenDestinationTable {
        has_page: Column<u8>, page: Column<i32>, kind: Column<i32>, has_point: Column<u8>,
        x: Column<f64>, y: Column<f64>, page_width: Column<f64>, page_height: Column<f64>,
        arguments: SpanColumn,
    }
}

table! {
    /// The embedded files' metadata, sorted by name (spec §8.11). `file_size`, not `size`, as C++.
    AttachmentTable {
        name: TextColumn, filename: TextColumn, description: TextColumn, mime_type: TextColumn,
        creation_date: TextColumn, modification_date: TextColumn, file_size: Column<i64>,
    }
}

table! {
    /// The document-level scripts with their text, sorted by name (spec §8.12).
    ScriptTable { name: TextColumn, script: TextColumn }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_newer_encryption_method_keeps_its_number() {
        assert_eq!(
            EncryptionMethod::from_code(99),
            EncryptionMethod::Unrecognized(99)
        );
        assert_eq!(EncryptionMethod::Unrecognized(99).code(), 99);
        assert_eq!(
            EncryptionMethod::from_code(sys::DPDF_CRYPT_AES).code(),
            sys::DPDF_CRYPT_AES
        );
    }
}
