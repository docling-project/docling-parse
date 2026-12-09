use docling_pdf_sys as sys;
use std::ffi::CStr;
use std::fmt;
use std::ptr;

/// The category of an [`Error`]: the C status codes (spec §1.3).
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
#[non_exhaustive]
pub enum ErrorKind {
    /// Load: encrypted, password missing or wrong.
    Password,
    /// Load: the file cannot be repaired.
    Damaged,
    /// Load: a feature the reader does not implement.
    Unsupported,
    /// A file missing or unreadable; the asset folder missing.
    Io,
    /// A load or page failure without a finer category.
    Unknown,
    /// A page over a cap: form XObjects nested too deep (5c part 1).
    OverLimit,
    /// An edit the editor refuses: a `read_only` editor, an argument it does not accept (4e).
    InvalidEdit,
    /// A read or use of a [`PdfEditorPage`](crate::PdfEditorPage) after its editor's page list
    /// changed (4e).
    StaleHandle,
    /// Writing the document failed (4e).
    Write,
    /// A NULL, out-of-range or ill-timed argument.
    InvalidArgument,
    /// The content was not produced (for example render on a non-renderable page).
    MissingContent,
    /// The run failed outside a page; it is over.
    Fatal,
    /// Anything unclassified, including out of memory.
    Internal,
}

impl ErrorKind {
    fn from_status(status: sys::dpdf_status) -> ErrorKind {
        match status {
            sys::DPDF_ERR_PASSWORD => ErrorKind::Password,
            sys::DPDF_ERR_DAMAGED => ErrorKind::Damaged,
            sys::DPDF_ERR_UNSUPPORTED => ErrorKind::Unsupported,
            sys::DPDF_ERR_IO => ErrorKind::Io,
            sys::DPDF_ERR_UNKNOWN => ErrorKind::Unknown,
            sys::DPDF_ERR_OVER_LIMIT => ErrorKind::OverLimit,
            sys::DPDF_ERR_INVALID_EDIT => ErrorKind::InvalidEdit,
            sys::DPDF_ERR_STALE_HANDLE => ErrorKind::StaleHandle,
            sys::DPDF_ERR_WRITE => ErrorKind::Write,
            sys::DPDF_ERR_INVALID_ARGUMENT => ErrorKind::InvalidArgument,
            sys::DPDF_ERR_MISSING_CONTENT => ErrorKind::MissingContent,
            sys::DPDF_ERR_FATAL => ErrorKind::Fatal,
            _ => ErrorKind::Internal,
        }
    }
}

/// An error of the library or of this crate: a category, a UTF-8 message, the 1-based page it
/// names, and for [`ErrorKind::Password`] whether the source carried a password (so it was wrong).
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Error {
    pub kind: ErrorKind,
    pub message: String,
    pub page_number: Option<i32>,
    pub password_supplied: Option<bool>,
}

impl Error {
    pub(crate) fn new(kind: ErrorKind, message: impl Into<String>) -> Error {
        Error {
            kind,
            message: message.into(),
            page_number: None,
            password_supplied: None,
        }
    }

    /// Takes the error of a failed call (`err` may be NULL when it could not be allocated).
    ///
    /// # Safety
    /// `err` is NULL or an error the caller owns; it is released here.
    pub(crate) unsafe fn take(status: sys::dpdf_status, err: *mut sys::dpdf_error_t) -> Error {
        if err.is_null() {
            return Error::new(ErrorKind::from_status(status), format!("status {status}"));
        }
        let message = CStr::from_ptr(sys::dpdf_error_message(err))
            .to_string_lossy()
            .into_owned();
        let (mut has_page, mut page) = (false, 0);
        sys::dpdf_error_page_number(err, &mut has_page, &mut page);
        let kind = ErrorKind::from_status(sys::dpdf_error_category(err));
        sys::dpdf_error_release(err);
        Error {
            kind,
            message,
            page_number: has_page.then_some(page),
            password_supplied: None,
        }
    }
}

impl fmt::Display for Error {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.write_str(&self.message)
    }
}

impl std::error::Error for Error {}

/// A clone, so `?` takes [`PageResult::page`](crate::PageResult::page)'s `&Error`:
/// `let page = r.page()?;` in a function returning [`Result`] (L244, IRS1).
impl From<&Error> for Error {
    fn from(error: &Error) -> Error {
        error.clone()
    }
}

/// `Result<T, docling_pdf::Error>`.
pub type Result<T, E = Error> = std::result::Result<T, E>;

/// Runs a fallible C call with an error out-parameter.
pub(crate) fn call(f: impl FnOnce(*mut *mut sys::dpdf_error_t) -> sys::dpdf_status) -> Result<()> {
    let mut err = ptr::null_mut();
    let status = f(&mut err);
    if status == sys::DPDF_OK {
        Ok(())
    } else {
        Err(unsafe { Error::take(status, err) })
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn question_mark_clones_a_borrowed_error() {
        fn page(result: std::result::Result<&i32, &Error>) -> Result<i32> {
            let page = result?;
            Ok(*page)
        }
        let error = Error::new(ErrorKind::OverLimit, "page 2 over a cap");
        assert_eq!(page(Err(&error)), Err(error.clone()));
        assert_eq!(page(Ok(&3)), Ok(3));
    }
}
