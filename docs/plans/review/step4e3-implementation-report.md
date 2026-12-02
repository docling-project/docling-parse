# Step 4e.3 implementation report: `docling_pdf._native.PdfEditor` in Python

Inputs: `LEDGER.md` U1–U9, L40, L42, L54, L60, L62, L63, L70, L99–L104; `review/step4e-scoping.md` §3–§6 (row 4e.3),
§7 b2, b3, b13, §10 risk 6; the 4e.1, 4e.2a, 4e.2b, 4e.2c and 4d.3 reports; `include/docling_pdf.hpp`;
`docling_pdf/pdf_editor.py` (the legacy signatures, L99 Q22); `tests/cpp/test_sdk_conformance.cpp` (the C++ runner).
Base: `fd029b1` (branch `main`). Commits: `6df73d7`, `203c36d`, `8ea8120` and the commit of this file. Range
`fd029b1..HEAD`.

**Verdict.** The 4e.3 scope is in:
- `_native.PdfEditor` and `PdfEditorPage` bind the whole C++ SDK editor of 4e.1–4e.2c: the open options, `page(n)`,
  `info()`, `source()`, `to_bytes()`, the raw objects, every edit and every read, and the views. `STALE_HANDLE`
  raises `StaleHandleError`.
- The GIL is released around every editor call and view read. `close()` waits for a call on another thread; a test
  of that has a bite.
- The stub is regenerated and drift-clean.
- The Python runner reads `editor.tsv` too, and all 750 rows of the four TSV files pass in Python.
- The ported tests, the lifetime test and the copy rules pass.
- The corpus run (b13), once: 466 documents and 4,686 pages, 333,165,528 values compared. There are 0 unexplained
  mismatches. Two differences between the two routes are explained and counted by name (§5); they need a host
  decision. The bite is caught.

No C ABI change and no engine change were made. No user decision is open; one host decision is (§6).

---

## 1. Commits and files

| Commit | What |
|---|---|
| `6df73d7` | binding (`PdfEditor`, `PdfEditorPage`, the three edit error types, `Source.bytes`); stub; the Python runner reads `editor.tsv` |
| `203c36d` | `tests/test_unit_native_editor.py` (ported tests, lifetime, copy rules, racing `close()`); the binding's header comment |
| `8ea8120` | the opt-in corpus parity function; `docling_pdf` re-exports the three edit error types; spec §1.3, §1.9, §4, §10, §11, §12 |
| (last) | this report |

Files: `src/python/native.cpp`, `docling_pdf/_native.pyi`, `docling_pdf/__init__.py`,
`tests/test_unit_native_conformance.py`, `tests/test_unit_native_editor.py` (new),
`tests/test_regression_native_parity.py`, `docs/api/spec.md`.

Not touched: the legacy `docling_pdf.PdfEditor`, its tests, the compat module, the C ABI, the C++ SDK, and
`docling_editor.h`.

## 2. API (spec §1.9 "Editor", §11)

- **`PdfEditor(*, source=None, strict=False, read_only=False, preserve_page_labels=True)`.** With no source, it is the
  empty document. It is move-only, so `copy` and `pickle` raise `TypeError`.
- **The C++ names and today's Python names (L99 Q22).**
  - Pages are 1-based, and every parameter is keyword-only.
  - The one exception is `page(page_no, renderable=False, *, <decode options>)`, which follows the `PageRequest`
    factories.
  - `None` stands for an empty `std::optional`, and an array can be any sequence of numbers.
- **Properties.**
  - `is_modified`.
  - `trailer` and `root_object`, at the C++ `trailer(2)` and `root_object(3)`: today's Python depths.
- **Methods.**
  - Reads and output: `page_count()`, `page()`, `info()`, `source()`, `to_bytes()`, `set_output_options()`,
    `get_object(*, object_id, depth=3)`.
  - Page edits: the 4e.2a page edits, and the 4e.2b document, form, annotation, attachment and script edits.
  - Views: `get_page`, `get_page_no`, `get_pages_showing_field`. These are views as returned and as passed in
    (4e.2c).
- **`PdfEditorPage`.**
  - Its reads are properties: `page_no`, the five boxes as `Rect`, `rotation`, `user_unit` and `annotations`.
  - Each read copies the view under the GIL, then reads without it.
  - A view outlives its editor wrapper, because it retains the editor.
  - Copying a view gives a new wrapper over the same view.
- **Errors.** `InvalidEditError`, `StaleHandleError` and `WriteError` are new subclasses of `Error`, re-exported from
  `docling_pdf`, as every earlier `_native` name was.
- **`Source.bytes`.** A new property: a 1-D contiguous `memoryview` (`B`) that retains the source. It is a binding
  over the 4e.1 C++ `Source::bytes()`, not an ABI change.
- **Call mutex.** The editor's wrapper is the same `guarded<T>` as `Parser`'s: the call mutex plus GIL release of
  4a.3. A view or source passed to an edit is copied under the GIL before the release.

## 3. What was run

| What | Result |
|---|---|
| `pytest tests/test_unit_native_conformance.py` (modules copied from `/tmp/step3b1/build-py`, `DOCLING_PDF_RESOURCES` set) | 772 passed: 750 rows of `slice`, `render`, `docinfo` and `editor.tsv`, plus 22 tests |
| Runner bite: eight `editor.tsv` values changed | exactly those 8 rows fail (lines 43, 50, 61, 111, 201, 301, 355, 374), before and after the refactor that satisfies the complexity lint; file restored |
| `pytest tests/test_unit_native_editor.py` | 12 passed |
| Racing-`close()` bite: `guarded::close` without its lock, rebuilt | the child fails (exit 1, an assertion); restored, rebuilt, 12 passed |
| Corpus parity, full corpus, once | 466 documents, 4,686 pages, 333,165,528 values in 142 fields (including 14,058 render-hash values and 98,215 encoded-image values), 291 s. 58 mismatches before §5's counting, all in the two route differences of §5. No load failures and no page failures in the corpus |
| The same function on the 5 documents with those differences, after the counting was added | passes: 259 pages; 78 links with a reversed `/Rect`; 8 pages with the `/DR` font timings |
| Parity bite: `dpdf_editor_page` flips `do_char_normalization`, rebuilt; `DOCLING_PDF_TEST_NATIVE_PARITY_LIMIT=20` | fails: 28 mismatches (`char`, `word`, `line` `.text` and `text`) on 7 of 126 pages; restored, rebuilt, passes |
| `ctest` in `/tmp/step3b1/build-py` after the bites' rebuilds | 20/20 |
| `uv sync --reinstall-package docling-pdf` and freshness check (B29) | exit 0 in 6 min 6 s. `_native` (13:18:04), `libdocling_pdf.dylib` (13:17:50) and `pdf_parsers` (13:18:04) are all newer than `native.cpp` (12:58:05) and `src/capi/docling_pdf.cpp` (13:10:37, its restore after the bite) |
| `pytest tests/test_unit_native_conformance.py tests/test_unit_native_editor.py` on the reinstalled package, without `DOCLING_PDF_RESOURCES` | **784 passed** |
| Stub regenerated twice from the reinstalled module | identical to the committed stub both times |
| `uv run pre-commit run --files <changed files>` (the 7 files and this report) | all hooks passed |

Not run, as the brief says: the full pytest suite, the sanitizers, and `ctest` in `build-native`, which was not
rebuilt (no C or C++ source differs from `fd029b1`).

## 4. Ported tests (`tests/test_unit_native_editor.py`) and what waits for 4f

| Legacy test | Ported as | Notes |
|---|---|---|
| F1 `test_unit_pdf_compat.py:339` `test_strict_reader_rejects_repaired_input` | `test_strict_open_rejects_repaired_input` | `DamagedError` |
| F3 `:200` `test_writer_merge_expands_transformed_media_box` | `test_overlay_expands_the_media_box` | `overlay_page(crop=True, expand=True)`, as the compat writer's `_overlay` |
| F3 `:219` `test_writer_merge_clips_to_transformed_crop_box` | `test_overlay_clips_to_the_transformed_crop_box` | the stamp's crop and trim boxes are set on a second editor and passed as its view |
| F4 `:353` `test_remove_page_clean_controls_stray_references` | `test_remove_page_clean_controls_stray_references` | `clean` and `detach_references` set together, as the compat writer does |
| `test_unit_pdf_editor.py:2344` `test_editor_shows_raw_objects` | `test_editor_shows_raw_objects` | JSON text; ids 9999 and 0 raise `InvalidArgumentError` (legacy: 0 is a `ValueError` raised before the call) |
| `:1607` `test_bookmark_style_and_position` (the lines the brief cites, 1627 and 1636) | `test_raw_bookmark_style_and_position` | **The build half waits for 4f:** `add_outline_item` and `update_outline_item` are JSON-spec inputs (L99 Q24). The legacy editor builds the fixture; the new editor reads `/C`, `/F`, `/Dest` and `/Count` through `info().outline()`'s `object` and `get_object` |
| `:2170` `test_editor_reads_until_first_change` | `test_editor_reads_until_first_change` | `is_modified` |
| F2, F6, F7 | `editor.tsv` rows | no legacy test |
| F5 (the result of `add_annotation`) | waits for 4f | PDF-syntax input |

New tests:
- `test_page_info_and_view_outlive_the_editor`, for an unedited and an edited editor. A page, its columns, its render,
  `info()`, a view, `source().bytes` and `to_bytes()` are all used after `close()`, `del` and `gc`.
- `test_copy_rules`.
- `test_close_waits_for_a_call_on_another_thread`, run in a subprocess. A worker decodes the slow page. The main
  thread asks `close()` 0.3 s later. The test asserts that `close()` returns only after the call (`asked < done <=
  closed`), that later calls raise `ClosedError`, and that the page stays valid.

## 5. Deviations and choices

- **JSON text, not dicts.** `get_fields()`, the view's `annotations`, `get_object`, `trailer` and `root_object`
  return JSON text, as C++ and the `viewer_preferences` precedent do (L99 Q26). Today's Python returns dicts. 4f's
  move of the legacy class can parse it.
- **`to_bytes()` returns a zero-copy `memoryview`.** Today's Python returns `bytes`.
- **`trailer` and `root_object` are properties at fixed depths,** as in today's Python. C++ takes a depth.
- **No Python conveniences.** There is no `"#rrggbb"` colour form, no `str` form for the XMP packet or attachment
  data, and no `remove_links`, `add_uri` or `get_form_text_fields`. Spec §11 leaves them to Python's own layer (4f).
- **Not re-exported.** `PdfEditor` and `PdfEditorPage` are not re-exported from `docling_pdf`, as the brief says:
  the legacy class holds both names. Spec §1.9 says so.
- **The parity test compares the two native routes,** the editor's page against the parser's page, with no legacy
  side, as b13 asks. Nothing is masked for object numbers: scoping F2's colour-space description is not a public
  value of a page.

## 6. Findings and open decisions

- **Introduced by 4e.3:** none found.
- **Found by the corpus run (the spec claim of 4e.1; the causes are pre-existing).** The editor decodes the
  document's own page. The parser decodes a one-page copy (`src/parse/pdf_decoders/document.h:403-425`). That gives
  two differences:
  1. **Reversed link `/Rect`: a public value.** On the editor's page, a link whose `/Rect` is stored reversed keeps
     that order (`y0 > y1`). The parser's copy runs qpdf's `fixCopiedAnnotations`, which writes `/Rect` normalized.
     This affects 78 links on 25 pages of 2 documents (`font_11.pdf`, `5626934442963300514-10.pdf`). The decoder
     reads `/Rect` as stored (`page.h` `add_page_hyperlink_from_annot`), so widgets would differ the same way; the
     corpus has no such widget.
  2. **AcroForm `/DR` font timings: not a content value.** The decoder loads the AcroForm `/DR` fonts from the
     document root (`page.h:665-690`). The one-page copy has no `/AcroForm` on a page without annotations, so on 8
     pages only the editor's `TIMINGS` has the six font keys. No other value differs.

  The test counts both by name and compares the rest exactly. Spec §11 states the claim with both exceptions.
  Proposed backlog entries:
  - **B44:** reversed link and widget `/Rect` differ between the routes.
  - **B45:** the `/DR` timings.
- **Upstream:** none.
- **Open (host):** for difference 1, decide whether to keep the scoped claim, or to normalize `/Rect` in the decoder
  so that both routes give `x0 <= x1` and `y0 <= y1`. The second would be an engine change
  outside 4e. It would change no parser value, since the parser's copy is already normalized; the editor route is
  new in 4e. The legacy editor's own reads were not checked. Until the host decides, the spec and the test describe it as is.
- **Open (user):** none.
