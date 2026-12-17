# Rust reference

The Rust API is the crate `docling-pdf` in `rust/docling-pdf`, over the raw bindings in `rust/docling-pdf-sys`.

<!-- not-final: packaging | the crates are not on crates.io (or docs.rs) yet; recheck when they are published -->

The crates are not published yet, so their reference is built locally. In a checkout, with the library built as in
[Installation](../getting_started/installation.md#native-build-with-cmake):

```sh
DOCLING_PDF_LIB_DIR=$PWD/build-native cargo doc --manifest-path rust/Cargo.toml --no-deps
```

`DOCLING_PDF_LIB_DIR` must be an absolute path. The reference is then in `rust/target/doc/docling_pdf/index.html`.

[The API specification, §1.10](../api/spec.md#110-rust) gives the crate's rules: ownership, borrows, threads and
errors. Each later section gives the Rust form of every entry.

!!! note "To be completed"
    A link to the published reference will follow.
