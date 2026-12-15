# Step 4d fix-up report (L97: a failing section fails the call)

Fix-up of the Codex review finding 1 (`review/step4d-external-review-codex.md`), as validated in
`review/step4d-external-review-validation.md`, with the user's choice Q21 → option A (L97).

## Commits (as the user, signed off; not pushed)

| Commit | What | Files |
|---|---|---|
| `f3f4da4` | `read_section` no longer swallows errors: `std::bad_alloc` is rethrown (→ `INTERNAL`), a `QPDFExc` fails the call with its category through the existing load mapping (`status_of_load_category(load_error::category_of(code))`), any other `std::exception` gives `UNKNOWN`; the message names the section. The builder's `unique_ptr` drops the snapshot and `*out` stays NULL. Spec: §5.1's sentence, the `dpdf_parser_document_info` error column, the categories 2/3/5 in the error table, the new fixture in §10's fixture list | `src/capi/docling_pdf.cpp` (+11 −2), `docs/api/spec.md` |
| `415440b` | `docinfo_damaged.pdf` (one page; `/Metadata` says `/FlateDecode`, holds `garbage`) from `make_fixtures.py`, which writes every other fixture byte-identical; the row `docinfo_damaged.pdf info call unsupported` (`docinfo.tsv:28`); the `call` token (the status of `document_info` on the row's own document) in the C, C++, Python and Rust runners, a few lines each next to `unknown_doc` | `tests/conformance/{make_fixtures.py,docinfo_damaged.pdf,docinfo.tsv}`, `tests/c/c_consumer.c`, `tests/cpp/test_sdk_conformance.cpp`, `tests/test_unit_native_conformance.py`, `rust/docling-pdf/tests/conformance.rs` |

No wrapper changed: C++, Python and Rust already turn the status into their error.

## Checks (L40)

| Check | Result |
|---|---|
| `cmake --build` both `/tmp/step3b1/build-native` and `build-py` | built |
| ctest `build-native` | **12/12**; `c_consumer` and its comma-locale run "408 rows, 0 failures", `sdk_conformance` "408 rows + closed, 0 failures" (407 before) |
| ctest `build-py` | **20/20** |
| `uv sync --reinstall-package docling-pdf` | exit 0; `_native` and `libdocling_pdf.dylib` 10:18, newer than the fix |
| `pytest tests/test_unit_native_conformance.py` | **430 passed** (429 before) |
| `cargo test --locked` on 1.100.1 (`DOCLING_PDF_LIB_DIR=/tmp/step3b1/build-native`, `DOCLING_PDF_RESOURCES=docling_pdf/pdf_resources`) | **20 passed**; `cargo fmt --check` clean |
| `pre-commit run --files <the 9 changed files>` | green after ruff reformatted one line of `make_fixtures.py` (committed in its formatted form) |

**Bite.** The C file restored to its `HEAD` state (the old catch), `build-native` rebuilt: `c_consumer` "FAIL line 28
(docinfo_damaged.pdf info): status ok, expected unsupported", 408 rows, 1 failure; `sdk_conformance` the same row
fails; Rust `conformance_rows` fails at `docinfo.tsv:28` with "status ok, expected unsupported". Then the fix was put
back, `build-native` rebuilt, and the checks above ran on it. Python was not bitten (it would need a second 6-minute
reinstall); it reads the same C library and the same row.

Not run, as briefed: the full suite, the corpus (the validation's count: 0 of 466 files have a failing section),
sanitizers, Rust 1.75, clippy. `bad_alloc` → `INTERNAL` has no test (no allocation-failure hook); by inspection.
