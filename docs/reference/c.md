# C reference

<!-- not-final: versioning | "the stable interface" and PROVISIONAL after 1.0; recheck at 1.0.0 -->
<!-- not-final: packaging | where the native install puts the header; recheck with the packaging step (Q150) -->

The C API is the library's stable interface: every other language is built on it. It is declared in one header,
`include/docling_pdf.h`, which the [native install](../getting_started/installation.md#native-build-with-cmake) puts
in `<prefix>/include`. Every function starts with `dpdf_`.

Where to read it:

- [The API specification](../api/spec.md) describes each function, its errors and its ownership rules. Start with
  the conventions in §1: [numbering](../api/spec.md#11-numbering), [ownership](../api/spec.md#12-ownership),
  [errors](../api/spec.md#13-errors), [threads](../api/spec.md#14-threads-blocking-and-memory) and
  [ABI evolution](../api/spec.md#16-abi-evolution).
- The header has a short comment on each entry. Entries marked `PROVISIONAL` may change after 1.0
  ([Versions and stability](../stability.md)).

!!! note "To be completed"
    A reference generated from the header will follow.
