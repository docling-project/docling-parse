**REQUEST CHANGES**

1. **P1 — Section failures return a successful, incomplete snapshot.**  
   [src/capi/docling_pdf.cpp:742](<repo>/src/capi/docling_pdf.cpp:742), [src/capi/docling_pdf.cpp:766](<repo>/src/capi/docling_pdf.cpp:766)  
   **Introduced by 4d.1; expanded in 4d.2. Blocking.**

   `read_section` catches every `std::exception`, logs a warning and continues. This also catches allocation failures and can retain rows appended before an exception. Callers cannot distinguish missing data from failed extraction.

   **Reproduced:** a loadable PDF whose `/Metadata` stream declares `/FlateDecode` but contains `garbage` makes `document_info()` succeed with `pdf_version == ""`, `xmp is None`, and default encryption values. The shared document-info reader throws before its result is copied. At the normal ERROR log level, the warning is invisible.

   Spec §5.1 explicitly documents this fallback, but it contradicts this review’s required failure contract. L93 notes the page-label consequence; it does not resolve that conflict.

   **Fix:** let section exceptions reach the existing C `guarded` boundary. The builder’s `unique_ptr` then discards the incomplete snapshot, returning an error with `*out == nullptr`. Update §5.1 and add one corrupt-XMP conformance case expecting failure. Leave the legacy readers unchanged.

No additional blocking finding in the reviewed surface:

- The snapshot owns its data; tables retain the snapshot, and Python views retain their columns. Rust’s new unsafe calls and `Send`/`Sync` markers follow those ownership and immutability guarantees. The C++ borrowing restrictions remain intact.
- Python and Rust’s shared call locks are sound: Python releases the GIL before waiting, and cancellation bypasses the lock. They provide weaker concurrency than C/C++: `document_info` waits behind `next()` and may wait until consumption finishes. That limitation is documented and explicitly accepted by L94/L95; b2 should not be read as promising concurrent progress in those wrappers.
- The destination record preserves kind and arguments without a page. The typed outline formatter and destination-method extraction show no further identified regression. Form omission, deferred structure tables, retained legacy readers and the temporary structure-reader cost follow the ledger.

**Verification:** all 126 Python `docinfo.tsv` rows and the detached memoryview/row-view lifetime check passed against the installed build. Header declarations, Rust bindings and actual library exports contain the same 108 functions, with no other exported functions. Three cross-owner rows only check their expected status in the typed wrappers; C exercises the actual rejection.

The reported corpus parity establishes agreement with legacy readers on that corpus, including the explicit XMP normalization comparison. It supplies no integer-page examples, independent outline-argument oracle, or named/open destination geometry oracle. The reported sanitizer bites demonstrate sensitivity to shared-state and missing-lock defects; they do not prove every scheduling interleaving.

Not rerun: corpus parity, sanitizers, Rust/MSRV builds, full suite or platform checks. No files changed.  
Remaining risk: malformed document sections currently produce ordinary successful snapshots until finding 1 is fixed.

