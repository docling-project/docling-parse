# Step 4f.7 implementation report: compat by composition, final checks of 4f

Inputs: `LEDGER.md` L110–L129 (L116 the split, 4f.7 = the scoping's 4f.6; L129 checkpoint 0, O1; L114 compat's half
of the destination rule; L128), L99 (Q22, Q23), L42, L60, L70; plan §7.3 and §14 "4f"; `review/step4f-scoping.md`
§3.10, §6, §7 (b) b16, b20, b23, b25, §8; the 4f.6a and 4f.6b reports.

**Progress note.** Done: (0) O1, (a) composition, (b) the gate, (c) docs, (d) final checks, this report. Nothing is
left for 4f.7.

## 1. Verdict

The pypdf compat module (`docling_pdf/compat/pypdf/`) is built on the public `docling_pdf.PdfEditor` and its
`PdfEditorPage` views, by composition. It imports only public names and touches no private attribute of an editor
object; a test enforces that. The pypdf page classes moved into `compat/pypdf/_page.py`. O1 is restored. All
final checks pass apart from the two known `test_unit_performance_report` failures. The 4f exit criteria are met
(§6). No ledger conflict found. No C, C++ or Rust code, binding, facade or `CHANGELOG.md` touched.

## 2. Commits (`f17f783..HEAD`, all as the configured user with sign-off)

| Commit | Checkpoint |
|---|---|
| `f17f783` | (0) O1 (L129): `_page_size` converts a (width, height) page size with `float()` and unpacks it before the native call, in `add_image` and `add_table_of_contents`; test `test_page_size_takes_numeric_strings_and_refuses_a_wrong_length` |
| `e85d52b` | (a) compat by composition; the shared layer keeps only what `PdfEditor` uses; L114 compat test |
| `106f6cd` | (b) the public-API gate test |
| `2f948ee` | (c) docs: `docs/editing.md`, README, `docs/api/spec.md` |
| (this) | the report |

11 files before this report, +926/−570 (`git diff --stat 5a867a9..2f948ee`). Nothing under `src/`, `include/`,
`rust/`, `tests/c`, `tests/cpp`, `CHANGELOG.md`.

## 3. What changed

### (0) O1 (L129)

Matched to `2171951` (before 4f.6a), whose `page_size_of` did `width, height = (float(v) for v in page_size)`:

- a sequence of the wrong length raises `ValueError` again (the unpacking's own message, "not enough values to
  unpack …" / "too many values to unpack …");
- numeric strings work (`("100", "200")` gives a 100 × 200 page);
- `add_table_of_contents` on a document without an outline returns `[]` before the size is looked at, as at
  `2171951` (and as the native call does for a bad value), so the conversion error is raised only when there is an
  outline. The value checks (finite, positive, names) stay native.

Bite: the test fails without the conversion (`TypeError`).

### (a) Composition

**Compat** (`docling_pdf/compat/pypdf/`):

- `_reader.py`/`_writer.py`: `PdfReader`/`PdfWriter`, unchanged signatures.
- `_compat.py`: `_PdfReaderCompat` (no base class) holds `self._pdf_editor`, a `PdfEditor`:
  - `PdfReader(stream, strict, password)` → `PdfEditor(source=stream, password=password, strict=strict,
    read_only=True)`;
  - `PdfWriter(clone_from=…)` → `PdfEditor(source=…, strict=…, preserve_page_labels=False)`;
  - `PdfWriter()` → `PdfEditor(preserve_page_labels=False)`.

  Every pypdf method translates to the public editor call: zero-based indices (negative from the end) → `page_no`,
  page objects → their `page_no` after an owner check, results back to zero-based (`outline`, `named_destinations`,
  `open_destination`, `get_fields` "pages" and without the editor's "bboxes", page `annotations`, `add_annotation`).
  Plain properties (`metadata`, `encryption`, `page_labels`, …) are delegated. Kept in compat, as argument and result
  translation: `before` in `add_outline_item` (sibling position from `outline`, then `move_outline_item`), fit
  objects → `left/top/zoom`, `encrypt(use_128bit, permissions_flag)` → algorithm and `allow_*`, `write()`'s
  `(bool, closed FileIO)` result, the unsupported-option refusals, the writer's `fileobj` probing.
- `_page.py` (moved from `_pdf_document.py`): `PdfPage`, `PdfEditablePage`, `PdfPages`, each over a `PdfEditorPage`
  (`_pdf_editor_page`) and the owning reader/writer (`_compat_owner`). Reads come from the view; edits read
  `view.page_no` and call the editor's page method with it (`rotate_page`, `overlay_page(crop=True, expand=…)`,
  `scale_page`, `scale_page_to`, `transform_page`, `set_page_box`, …). b20: a stale view raises
  `PdfStaleHandleError` from `view.page_no`; a foreign page fails the owner check; the gap between the two locked
  calls is documented in the module docstring. b23: slices are per-index views.
- `append`/`merge`: a reader, writer or editor is used as it is; any other source is opened once as a read-only
  `PdfEditor` (counted, then copied from, then closed). Page objects in the selection are checked against the source
  and rechecked after the whole selection is read (b20).

**Core** (`_pdf_document.py`, `pdf_editor.py`) — only what composition replaces:

- moved to compat: `PdfPage`, `PdfEditablePage`, `PdfPages`, `_check_expand`, `_PageView.annotations` (the
  zero-based one; `PdfEditorPage` keeps its one-based one), the `FileIO` result of `_write`;
- deleted (compat was their only user): `_get_fields` (zero-based), `_source_page_count`, `_page_handle` and the
  page-object branches of `_remove_page`, `_add_outline_item`, `_add_annotation`; `_pages`/`_get_page` (replaced by
  `_page_count()` and `_view()`);
- the page edits that `PdfEditor` reached through the pypdf page class (`rotate_page`, `set_page_rotation`,
  `set_page_box`, `scale_page`, `scale_page_to`, `transform_page`, `transfer_page_rotation_to_content`,
  `overlay_page`, `draw_text`) call the native editor directly through `_edit_page` (same conversions, checks and
  errors); `PdfEditor._page_class = PdfEditorPage`, so the `_page_view` re-wrapping went. The editor's native
  handle is still `editor._native`, so the insert-race test's seam (4f.6b §8) is unchanged.
- **Interop hook** (design choice, for the host to see): the public editor keeps accepting compat objects (pinned
  by tests: `PdfEditor(source=PdfReader(…))`, `append(source=reader)`, `insert_page(page=reader.pages[1])`,
  `overlay_page(source_page=…)`). `_source_of` reads `getattr(source, "_pdf_editor", source)` and page arguments
  `getattr(page, "_pdf_editor_page", page)` (`_page_view_of`). The dependency points from the editor to two
  attribute names, not to the compat module; compat uses no private editor API for it. The alternative, the editor
  importing compat, would invert the layering.

The public API is unchanged: a snapshot of every public name and signature of `PdfReader`, `PdfWriter`, the two page
classes, `PdfPages`, `PdfEditor` and `PdfEditorPage` before and after (`/tmp/step4f7/api_snapshot.py`) differs only
in type annotations (`_PageView` → `Any`, `PdfSource | _PdfDocument` → `Any`).

**Behaviour check.** 110 compat and interop cases (errors with type, message and category, results;
`/tmp/step4f7/diffcheck.py`) run on `f17f783` and on the new code: identical except one message (§5, change 1).

### (b) The gate

`tests/test_unit_pdf_compat.py::test_compat_uses_only_the_public_api`, an AST check of every file under
`docling_pdf/compat/`:

- `from docling_pdf… import` only from `docling_pdf.pdf_editor` (names in its `__all__`), `docling_pdf.pdf_errors`
  and `docling_pdf` (names without a leading underscore), or compat itself; no `import docling_pdf…`;
- the text contains neither `_native` nor `pdf_parsers`;
- every underscore attribute accessed, and every underscore identifier in a string (`getattr`), is compat's own
  (`_compat_*`) or one of the two hook names, and none is an attribute of a `PdfEditor` or `PdfEditorPage`
  instance (`dir()` of live objects, so instance attributes such as `_native` count); the hook names are not editor
  attributes either.

Bites, each restored afterwards: `self._pdf_editor_page._checked_index()`, `from docling_pdf._pdf_document import
_box`, `from docling_pdf.pdf_editor import _PageView`, `getattr(view, "_view")` — each fails the test.

The signature-parity test against pypdf 6.21.1 (`test_compatibility_method_signatures`, 4 cases) passes unchanged.

### (c) Docs

- `docs/editing.md`: a new section "Opening options and native access" (b25): `password` text or bytes (and on
  `append`), `strict`, `read_only`, `preserve_page_labels`, `page()`, `info()`, `source()`, `detach_references`,
  `outline_item`, `crop`/`expand`, `add_annotation`'s result, `encrypt`; the pypdf section says how an integer
  destination page is read (L114).
- README: one paragraph pointing there.
- `docs/api/spec.md`: the deleted Python helpers (`_pdf_password`, `_decode_xmp`, `_pdf_syntax`, the TOC and image
  layout, `write_path`) are described as the pre-4f code the native functions port; "Python keeps Pillow until 4f.6"
  now says Python decodes with Pillow. Stale plan text (scoping §8) untouched.

## 4. Verification per checkpoint (L40)

| Checkpoint | Run | Result |
|---|---|---|
| baseline (`5a867a9`) | compat, editor ×4, output, form files | 246 passed, 1 skipped |
| (0) | `test_unit_pdf_editor{,_safety,_navigation}.py` | 143 passed; new test fails without the fix |
| (a) | the seven files + `test_unit_native_editor.py` + `test_regression_locale_safety.py` | 284 passed, 1 skipped |
| (b) | `test_unit_pdf_compat.py` | 35 passed; four bites fail |
| (a)–(c) | pre-commit on the changed files | clean (mypy found 6 typing issues in the first draft, fixed before commit) |

## 5. Behaviour changes

Compat behaviour changes with a ledger basis:

- **L114 (compat half):** an integer destination page reads as its 0-based index in `outline`,
  `named_destinations`, `open_destination`, page `annotations` and `append`'s outline import; pypdf's object-number
  reading is dropped. This already held since 4f.2/4f.6a through the native reads; 4f.7 adds the test
  (`test_integer_destination_page_is_a_zero_based_index`, fixture `tests/conformance/destinations.pdf`).
- **L129 (O1):** restored as described in §3 (0).

Other changes, for you (not decided by me):

1. **Message of a load error of an appended source.** `writer.append(<damaged bytes>)` still raises `PdfLoadError`
   (DAMAGED, same key), but its message now comes from opening the source ("PDF buffer: unable to find trailer …")
   instead of counting its pages ("page count: unable to find trailer …"). C3 (L128) accepted native messages; this
   is the same kind.
2. **Error category of an appended source in an unusual corner (not observed).** Compat used to count an appended
   source's pages with `_native.page_count` under `_load_errors(all_categories=False)`: a native error other than
   password, damage or I/O was a `PdfEditError`. It now opens the source with `PdfEditor(source=…, read_only=True)`,
   where every native load error is a `PdfLoadError` and a refused argument a `ValueError`, as `PdfReader` has always
   reported them. I found no input that reaches it (an unsupported security handler might); the 110-case check and
   the tests show no difference.
3. **Error order when two arguments are wrong at once.** `writer.add_outline_item("t", 99, before=<not a sibling>)`
   now raises `IndexError` (the page) where it raised `PdfEditError` (the sibling): compat resolves the page before
   the sibling. One of the two errors is raised either way.
4. `PdfEditor.get_page_no(page=<compat page>)` raises `ValueError` ("belongs to another document"), as before; a
   compat page no longer is a `_PageView` subclass (`isinstance` against private classes changes; no public name).

## 6. 4f exit evidence (plan §14 "4f")

| Criterion | Where | Result |
|---|---|---|
| Encrypted round-trip per security revision, C | `tests/c/c_consumer.c` over `tests/conformance/editor4f.tsv:19-41` (RC4-40 R2, RC4-128 R3, AES-128 R4, AES-256-R5 R5, AES-256 R6: `encrypt`, `to_bytes`, reopen with user, owner, wrong and no password; `append` of the encrypted output) | **1019 rows, 0 failures**, also under `LC_ALL=de_DE.UTF-8` |
| … C++ | `tests/cpp/test_sdk_conformance.cpp` over the same rows | **1019 rows + closed, 0 failures** |
| … Python (native binding) | `tests/test_unit_native_conformance.py` over the same rows | **1041 passed** (269 of them `editor4f` rows) |
| … Python (public `PdfEditor`/compat) | `test_unit_pdf_compat.py::test_compatibility_encryption_algorithms` (R2–R6 through `PdfWriter`, read back by pypdf), `test_unit_pdf_output.py::test_password_interoperability_in_both_directions` (5 algorithms × text/bytes pairs, both directions with pypdf), `test_encryption_defaults_differ_at_the_api_boundary` | pass (full suite, §7) |
| … Rust | `rust/docling-pdf/tests/conformance.rs` over the same rows, 1.100.1 and 1.75.0 | **27 passed** on both toolchains; 1019 rows, 0 failures, 5 inputs Rust's types refuse |
| Compat parity tests green | `tests/test_unit_pdf_compat.py` (signature parity vs pypdf 6.21.1 and behaviour) | **35 passed** (`test_compatibility_method_signatures`: 4 cases, unchanged) |
| No private API used by the compat module | the gate, §3 (b) | passes; four bites caught |

## 7. Final checks (d)

| Check | Result |
|---|---|
| `cmake --build /tmp/step3b1/build-native`, `…/build-py` (both relinked: their binaries predated `050c79b`'s commit time; no source change since) | exit 0 |
| ctest `build-native` | **14/14** |
| ctest `build-py` | **22/22** |
| C `c_consumer tests/conformance docling_pdf/pdf_resources` | **1019 rows, 0 failures** |
| C, `LC_ALL=de_DE.UTF-8 … locale` | **1019 rows, 0 failures (comma-decimal locale)** |
| C++ `sdk_conformance` | **1019 rows + closed, 0 failures** |
| Python runner `tests/test_unit_native_conformance.py` | **1041 passed** |
| Rust `cargo test --locked`, 1.100.1 (`DOCLING_PDF_LIB_DIR=/tmp/step3b1/build-native`) | **27 passed**; `conformance_rows`: 1019 rows, 0 failures, 5 inputs Rust's types refuse |
| Rust `cargo test --locked`, 1.75.0 | **27 passed** |
| `DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources uv run --no-sync pytest tests` | **2356 passed, 2 failed, 18 skipped of 2376**, 25 min 30 s. The 2 failures are the known `test_unit_performance_report::test_incremental_launcher_checks_cache_before_building[compatible-…]` and `[after-sync-…]`. 2376 = 4f.6b's 2373 + the three new tests (O1, L114, gate); the same 18 skips |
| `uv run --no-sync pre-commit run --all-files` | all passed (ruff format, ruff, mypy, uv-lock, locale hook) |

Notes on the runs:

- The suite ran against `build-py`'s fresh `_native`, `pdf_parsers` and `libdocling_pdf.dylib`, copied in-tree. That
  library's built-in resource path is its build directory, so the run needs `DOCLING_PDF_RESOURCES`. A first run
  without it (`uv run pytest tests`) stopped at collection with "asset folder not found" (3 errors, environment only).
  After the checks I put back the in-tree binaries that were there before (gitignored; they find the resources
  without the variable) and reran the compat and editor files: 135 passed.
- Rust: `cargo test --locked --test conformance -- --nocapture` failed twice in `conformance_rows` with "assets are
  loaded once per process; call dpdf_set_resources_dir before the first parser". That is F1 (§8), not a 4f.7
  change. The plain `cargo test --locked` runs pass, and so did 6 more runs of `--test conformance`.

## 8. Findings (L42)

- **Introduced by 4f.7:** none found. (mypy found 6 typing errors in the first draft of the composition; fixed
  before the commit.)
- **F1 — pre-existing (4f.5), test only, not critical; proposed backlog B53.** In
  `rust/docling-pdf/tests/conformance.rs`, `conformance_rows` calls `set_resources_dir` and unwraps the result
  (`:2357`). `write_to_path_refuses_a_path_that_is_not_utf8` (`:2378`, added in 4f.5) runs in parallel and creates a
  `PdfEditor`. When it wins the race, it loads the assets first, `set_resources_dir` then refuses, and the whole row
  test fails. I reproduced it twice with `--nocapture` (the timing changes), and never in 7 plain runs;
  `--test-threads=1` passes. This probably explains L124's unexplained single Rust failure. A later one-line fix: the
  path test sets the same resource directory first, or the two tests share a `std::sync::Once`.
- **Upstream:** none.

## 9. Open questions

- **O2 (the interop hook, §3 (a)):** the public editor accepts compat documents and pages through their
  `_pdf_editor` / `_pdf_editor_page` attributes. Keep this, or choose another shape? Nothing else in 4f.7 depends on
  the choice.
- The changes in §5 items 1–4 are listed for you. I decided none of them.
