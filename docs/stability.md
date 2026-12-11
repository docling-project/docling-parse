# Versions and stability

<!-- not-final: versioning | the 0.x promise (L290, L312); recheck at each 0.x minor and at 1.0.0 -->

docling-pdf is released as `0.x` versions until `1.0.0`. The first release is `0.1.0`.

## What a 0.x version promises

- **Patch releases keep the ABI.** `0.1.1` works with a program built against `0.1.0`: you can swap the library
  without building your program again.
- **A new minor version may break it.** `0.2.0` may change, rename or drop functions, types and fields, in C, C++,
  Python and Rust. Read the release notes before you move to a new minor version.
- **Within one minor version** the library follows the evolution rules of the API specification: new functions,
  new table fields and new enum values may appear; nothing that exists is renamed or changes meaning. The rules are
  in [§1.6 ABI evolution](api/spec.md#16-abi-evolution).
- **Provisional items** may change even later. [§11](api/spec.md#11-pdfeditor) lists them. The header marks them
  `PROVISIONAL`, and the C++, Python and Rust docs say "Provisional".

The ABI number is `0` in every 0.x release (`dpdf_abi_version()`, `docling_pdf.abi_version()`), so it cannot tell
one 0.x minor from another. The C++ SDK and the Rust crate check that number when they start.

<!-- not-final: packaging | the per-minor library file name comes with the packaging step (L290 (b), L312); recheck when the install tree has it -->

A native install will guard against a library of another minor version by its file name, one per minor version
(for example `libdocling_pdf.so.0.1`). The Python wheels bundle their own library, so this does not affect them.

## In Rust

Cargo treats each 0.x minor as a breaking release: `docling-pdf = "0.1"` means `>=0.1.0, <0.2.0`.

<!-- not-final: packaging | the crates are not on crates.io yet (publish = false); recheck when they are published -->

The crates are not published yet; see [Installation](getting_started/installation.md#rust).

## The command line is experimental

<!-- not-final: cli | the CLI's stability promise; recheck before 1.0.0 -->

The `docling-pdf` command has no stability promise. Its commands, options and output names may change in any
release, also in a patch release.

## What 1.0 will freeze

`1.0.0` freezes ABI 1. From then on, the core and shim items of the C ABI (the shim items are the ones `docling_pdf.compat.pypdf` needs), and the C++, Python and Rust
calls over them, change only by addition, as [§1.6](api/spec.md#16-abi-evolution) describes. The provisional items
stay open to change.
