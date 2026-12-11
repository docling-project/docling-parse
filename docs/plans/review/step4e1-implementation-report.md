# Step 4e.1 implementation report: the PdfEditor handle in C and C++ (no edits)

Inputs: `LEDGER.md` (U1–U9, L12 D3, L40, L42, L54, L60, L62, L63, L70, L99, L100), `review/step4e-scoping.md` §3,
§4, §5, §6 row 4e.1, §7 (b) b2–b5, b7–b12, b16, plan §7.1, §8, §9, §14 "4e", `docs/api/spec.md`, the 4d reports.
Base: `dc5290a` (branch `main`). Commits: `e1363f3`, `f7cb6ed`, `be2700e`, `fc6dc8b`, `46a3d55` and the commit of this
file. Range `dc5290a..HEAD`.

**Verdict.** 4e.1's scope is in. `dpdf_editor_t` (refcounted; C++ `PdfEditor`, move-only) opens with `strict`,
`read_only` and `preserve_page_labels`, or creates an empty document. `page(n)` returns the parser's `dpdf_page_t`,
decoded and finalized under the editor's lock. It takes its decode options from a `dpdf_request_t` used only to
carry them, and refuses an eager render. `info()` uses the 4d builder and, in edit mode, reports the output's
encryption (b7). `source()` and `to_bytes()` both return a source (b8, b9), read with the new `dpdf_source_bytes`.
The raw objects are three named calls returning JSON text (b10). Codes 10–12 are live.

Tests:
- 91 rows in the new `editor.tsv` pass in C and C++, and an eight-value bite fails on exactly those eight rows in
  each runner.
- The finalization proof finds no use of freed memory under the address and undefined-behaviour checkers, and its
  bite (the editor owns the page content, the page borrows it) is caught as use of freed memory.
- The detached-pages case shows no data races over 200 iterations, and its bite (`page_count` without the editor's
  lock) is caught as a data race.
- ctest passes in both build directories (12/12, 20/20), `cargo test` with 1.100.1 passes, and the Python
  conformance test passes against the new library.
- The existing 408 rows are unchanged. The exported `dpdf_*` functions go from 108 to 124.

No user decision is open. Six API choices need the host's eye (§4 D1–D6).

---

## 1. Commits and files

| Commit | What |
|---|---|
| `e1363f3` | C ABI: `dpdf_editor_t` with 15 functions, `dpdf_text_release`, `dpdf_source_bytes`; `docling_editor` gains `decode_finalized_page` and `read_current_document` (the two additive methods b2 allows) |
| `f7cb6ed` | C++ SDK: `PdfEditor`, `EditorOptions`, `Source::bytes()`, `InvalidEditError`, `StaleHandleError`, `WriteError` |
| `be2700e` | `tests/conformance/editor.tsv` (91 rows) and the C and C++ runners' editor route and verbs |
| `fc6dc8b` | `run_lifecycle`: `editor_page_after_release` (b5), `editor_pages_detached`, an optional case filter (argv[4]) |
| `46a3d55` | spec §11 PdfEditor; §1.2, §1.3, §1.4, §1.8, §4, §10, §12 |
| (last) | this report |

Files: `include/docling_pdf.h`, `include/docling_pdf.hpp`, `src/capi/docling_pdf.cpp`, `src/engine/docling_editor.h`
(two methods added, nothing else changed), `docs/api/spec.md`, `tests/c/c_consumer.c`,
`tests/cpp/test_sdk_conformance.cpp`, `tests/cpp/test_run_lifecycle.cpp`, `tests/conformance/editor.tsv` (new).

Not touched:
- `release_native_memory_every_n_pages`, `native_memory.h`, `do_thread_safe`;
- the renderer engine and the parser/renderer split;
- the legacy pybind11 editor and `edit_bindings.h`, `docling_pdf/pdf_editor.py`, the compat module;
- Python and Rust;
- `slice.tsv`, `docinfo.tsv` and every fixture PDF.

Nothing was deleted. In `docling_pdf.cpp`, three helpers were factored out of existing functions without changing
what they do: `require_assets` (out of `dpdf_parser_create`), `decode_config_of` (out of `dpdf_run_create`, which
keeps its eager line), and `copy_encryption` (out of `build_document_info`). `slice.tsv`, `docinfo.tsv` and the
Python and Rust tests that read them show that nothing changed.

## 2. API added

C, 16 functions:
- **The source's bytes:** `dpdf_source_bytes`.
- **Open and create:** `dpdf_editor_open(source, strict, read_only, preserve_page_labels, out, err)`,
  `dpdf_editor_create_empty`.
- **State and pages:** `dpdf_editor_page_count`, `dpdf_editor_is_modified`,
  `dpdf_editor_page(editor, page_number, options_or_null, out, err)`.
- **Document info and bytes:** `dpdf_editor_info`, `dpdf_editor_source`, `dpdf_editor_to_bytes`.
- **The one edit:** `dpdf_editor_set_output_options`.
- **Raw objects:** `dpdf_editor_get_object`, `dpdf_editor_trailer`, `dpdf_editor_root_object`, and
  `dpdf_text_release` to free their text.
- **Handle:** `dpdf_editor_retain`, `dpdf_editor_release`.

C++:
- `PdfEditor(const Source&, const EditorOptions& = {})` and `PdfEditor(const EditorOptions& = {})`;
- `page_count()`, `is_modified()`, `page(int, const DecodeOptions& = {})`, `info()`, `source()`;
- `to_bytes()`, which returns a `Column<std::uint8_t>`;
- `set_output_options(bool = true, const std::string& = "preserve", bool = false)`;
- `get_object(int, int = 3)`, `trailer(int = 2)`, `root_object(int = 3)`;
- `Source::bytes()`;
- the three edit error types.

Spec §11 has the full table.

Engine, the two additive methods:
- `decode_finalized_page(page, config)` decodes and calls `finalize()` under `parser_mutex` (b5).
- `read_current_document(f)` runs `with_document` under the same lock with the C numeric locale. The 4d builder
  reads the current document through it.

Behaviour worth knowing:
- The first edit copies the document. From then on, `info()`, `page(n)`, the raw objects and `source()` read the
  copy.
- `set_output_options` checks `object_streams` before it copies anything, so a refused call leaves `is_modified`
  false. A test row shows this.
- A `read_only` editor refuses `set_output_options` with `INVALID_EDIT`.

## 3. What was run

| Run | Result |
|---|---|
| `c_consumer` (slice + docinfo + editor) | 499 rows, 0 failures (408 + 91) |
| `sdk_conformance` | 499 rows + closed, 0 failures |
| Row bite: eight expectations changed in a scratch copy of `editor.tsv` (create_empty, eager refusal, bogus `object_streams`, `is_modified`, `output source`, trailer substring, edited encryption, lifetime value) | C: 8 failures, C++: 8 failures, exactly those rows |
| ctest `build-native` | 12/12 |
| ctest `build-py` | 20/20 |
| `cargo test --locked` (1.100.1, `DOCLING_PDF_LIB_DIR=/tmp/step3b1/build-native`) | all suites ok |
| `tests/test_unit_native_conformance.py` (slice + docinfo rows through Python), against the new library (`DYLD_LIBRARY_PATH=/tmp/step3b1/build-py`, `DOCLING_PDF_RESOURCES`): the in-tree `docling_pdf/libdocling_pdf.dylib` is an older local build without the editor | 430 passed |
| Address and undefined-behaviour checkers, `run_lifecycle … 1 editor_page_after_release` (macOS, `/tmp/step4e1/san/build.sh`) | clean |
| Bite of it: the editor keeps the finalized content, and the page holds a non-owning pointer to it | caught: use of freed memory in `render_full` after the editor's release |
| Thread checker, `run_lifecycle … 200 editor_pages_detached` | 200 iterations, no data races |
| Bite of it: `docling_editor::page_count` without the editor's lock | caught: a data race between `page_count` and `set_output_options` (`ensure_destination`) |
| `uv run pre-commit run --files <changed files>` | passed |

Nothing else ran under the checkers: no other runner, no full pytest, no corpus run (L40).
`run_lifecycle` at 20 iterations takes about 2 s. The finalization case runs on iteration 0 only, because it has
no race to repeat.

## 4. Deviations and choices for the host

None of these is a user decision under the brief's test, but each is an API choice a reviewer could look at.

- **D1. JSON text form.** The JSON text is a caller-owned `char*` freed with `dpdf_text_release`, not a span tied
  to a handle. The text is built per call and nothing else owns it. The C++ SDK copies it into a `std::string`.
- **D2. C++ `to_bytes()` returns a `Column<std::uint8_t>`.** This is the zero-copy, retaining view (b9), as for
  the XMP packet and pixels. C keeps the `dpdf_source_t`, so `dpdf_source_bytes` and parsing need no copy. The
  C++ `source()` returns a `Source`.
- **D3. `read_only` refuses edits only.** Reads, `to_bytes` and `source()` stay allowed. In 4e.1 the only edit is
  `set_output_options`.
- **D4. `page(n)` out of range is `INVALID_ARGUMENT`.** The range is checked before the decode, as for a run's
  selection. More generally, a read that the engine refuses as `invalid_edit` is reported as `INVALID_ARGUMENT`;
  only edits give `INVALID_EDIT` (spec §11). The pre-check and the decode take the editor's lock separately. Once
  4e.2 can change the page list between them, the engine's own range check still holds, and its category is mapped
  to `INVALID_ARGUMENT`.
- **D5. The C++ empty constructor refuses `strict` and `read_only`** with `InvalidArgumentError`, because they only
  mean something for an opened file. C's `dpdf_editor_create_empty` has no such parameters.
- **D6. `to_bytes` writes without a password** (`shortcut:` comment in `dpdf_editor_to_bytes`). The output
  password arrives with 4e.2's encryption, and the write to a path with 4f.

Other deviations:
- The finalization proof is a `run_lifecycle` case run once under the address checker. It does not run over both
  conformance runners, because the brief limits sanitizer runs to this proof. The conformance rows have an
  `editor_lifetime` verb that checks the same property in normal builds.
- The thread-checker run has only the lock bite. The caching bite cannot cause a race in that case, because the
  editor outlives the page there. The caching bite is the address checker's.
- In the C++ runner, `output`'s has_password field means "the bytes need a password". `Source::has_password()` is
  private in the SDK, and was not made public for a test. The two runners agree on every row.
- No reopen in C or C++. The legacy Python `open()` reopens. Note for 4e.3 (it can be a new editor on the same
  source).
- 4e.1's only edit is `set_output_options`. The `edited=1` option and the thread-checker case's writer use it.
  §3.6's `unchanged` verb for refused edits comes with 4e.2's edits. In 4e.1 the `edit` verb's second expected
  value (`is_modified` after the call) covers the refused `set_output_options`.

## 5. Findings

- **Introduced:** none found.
- **Pre-existing:**
  - B43: `is_modified` is true after a refused first edit that had already copied the document. 4e.1 cannot reach
    it: `set_output_options` checks before it copies. The C header and spec §11 note it.
  - An editor page's load error carries the engine's message (`damaged_page.pdf` page 2: "page references
    /Contents 7 0 R …") but no page number. The engine's editor error has none. Spec §11 says so. A page number
    could be added in the C ABI from the call's argument. That is a choice for later, not needed for 4e.1.
- **Upstream:** none.

## 6. Open decisions

None for the user. The host may want to confirm D1–D6.
