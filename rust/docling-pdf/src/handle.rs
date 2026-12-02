use crate::error::{call, Error, ErrorKind, Result};
use docling_pdf_sys as sys;
use std::ptr::{self, NonNull};

/// A C handle type with retain and release (spec §1.2).
pub(crate) trait Ref {
    unsafe fn retain(p: *mut Self);
    unsafe fn release(p: *mut Self);
}

macro_rules! refs {
    ($($t:ty: $retain:ident, $release:ident;)*) => {$(
        impl Ref for $t {
            unsafe fn retain(p: *mut Self) { sys::$retain(p) }
            unsafe fn release(p: *mut Self) { sys::$release(p) }
        }
    )*};
}

refs! {
    sys::dpdf_source_t: dpdf_source_retain, dpdf_source_release;
    sys::dpdf_parser_t: dpdf_parser_retain, dpdf_parser_release;
    sys::dpdf_run_t: dpdf_run_retain, dpdf_run_release;
    sys::dpdf_page_t: dpdf_page_retain, dpdf_page_release;
    sys::dpdf_table_t: dpdf_table_retain, dpdf_table_release;
    sys::dpdf_image_t: dpdf_image_retain, dpdf_image_release;
    sys::dpdf_encoded_image_t: dpdf_encoded_image_retain, dpdf_encoded_image_release;
    sys::dpdf_document_info_t: dpdf_document_info_retain, dpdf_document_info_release;
    sys::dpdf_editor_t: dpdf_editor_retain, dpdf_editor_release;
    sys::dpdf_page_view_t: dpdf_page_view_retain, dpdf_page_view_release;
}

/// One reference: clone = retain, drop = release. Neither `Send` nor `Sync`; each wrapper
/// states its own markers.
pub(crate) struct Handle<T: Ref>(NonNull<T>);

impl<T: Ref> Handle<T> {
    pub(crate) fn as_ptr(&self) -> *mut T {
        self.0.as_ptr()
    }

    /// A handle from a create or next call, which returns it with one reference.
    pub(crate) fn create(
        f: impl FnOnce(*mut *mut T, *mut *mut sys::dpdf_error_t) -> sys::dpdf_status,
    ) -> Result<Handle<T>> {
        let mut out = ptr::null_mut();
        call(|err| f(&mut out, err))?;
        Handle::adopt(out)
    }

    pub(crate) fn adopt(p: *mut T) -> Result<Handle<T>> {
        NonNull::new(p)
            .map(Handle)
            .ok_or_else(|| Error::new(ErrorKind::Internal, "the library returned no handle"))
    }
}

impl<T: Ref> Clone for Handle<T> {
    fn clone(&self) -> Self {
        unsafe { T::retain(self.as_ptr()) };
        Handle(self.0)
    }
}

impl<T: Ref> Drop for Handle<T> {
    fn drop(&mut self) {
        unsafe { T::release(self.as_ptr()) }
    }
}
