# Step 4e.2a implementation report: page edits, append and overlay in C and C++

Inputs: `LEDGER.md` (U1–U9, L40, L42, L54, L60, L62, L63, L70, L99–L101), `review/step4e-scoping.md` §3 (§3.6), §4,
§5, §6 row 4e.2, §7 (b) b6, b11, b12, b16, `review/step4e1-implementation-report.md`, `docling_pdf/pdf_editor.py` and
`_pdf_document.py` (the names and parameters, L99 Q22), `src/engine/docling_editor.h`.
Base: `1a0a78f` (branch `main`). Commits: `46a0b78`, `b748ef9`, `eb9f088` and the commit of this file. Range
`1a0a78f..HEAD`.

**Verdict.** 4e.2a's scope is in. The C ABI and the C++ `PdfEditor` gain the page edits (remove with `clean` and
`detach_references`, move, rotate and set rotation, set box, scale and scale to, transform, transfer rotation to
content, duplicate, insert blank, draw text), `append` (`page_nos`, `before_page_no`, `import_outline`,
`outline_item`: F2) and `overlay_page` (`over`, `fit`, `ctm`, `crop`, `expand`: F3), with today's Python names and
1-based page numbers resolved at the call. 101 new `editor.tsv` rows pass in C and C++; an eight-value bite fails on
exactly those eight rows in each runner. ctest passes in both builds (12/12, 20/20) and `cargo test` with 1.100.1
passes. The 499 existing rows are unchanged. `docling_editor.h` is not touched. L101 D6 is fixed in the spec (the
code comment already said 4f). No user decision is open; five API choices need the host's eye (§4 D7–D11), and one
scoping question (§6).

---

## 1. Commits and files

| Commit | What |
|---|---|
| `46a0b78` | C ABI: 14 functions; C++ `PdfEditor` methods, `AppendOptions`, `OverlayOptions` |
| `b748ef9` | `editor.tsv` (101 rows), the C and C++ runners' `edit` verb for every op, `do=` edits, the empty document `-`, `unchanged`; the C ABI names a page of the other document 1-based on the error path |
| `eb9f088` | spec §11 (page edits, atomicity), §1.3, §10, §12, the header line; output encryption and password named 4f (L101 D6) |
| (last) | this report |

Files: `include/docling_pdf.h`, `include/docling_pdf.hpp`, `src/capi/docling_pdf.cpp`, `docs/api/spec.md`,
`tests/c/c_consumer.c`, `tests/cpp/test_sdk_conformance.cpp`, `tests/conformance/editor.tsv`.

Not touched: `src/engine/docling_editor.h` and `src/edit/*`; `release_native_memory_every_n_pages`,
`native_memory.h`, `do_thread_safe`; the renderer engine and the parser/renderer split; the legacy pybind11 editor,
`docling_pdf/pdf_editor.py`, the compat module; Python and Rust; `slice.tsv`, `docinfo.tsv` and every fixture PDF.
Nothing was deleted.

## 2. API added

C (124 → 138 exported `dpdf_*` functions):

| C | C++ (`PdfEditor`) |
|---|---|
| `dpdf_editor_remove_page(ed, page_no, clean, detach_references, err)` | `remove_page(int, bool clean = false, bool detach_references = true)` |
| `dpdf_editor_move_page(ed, page_no, to_page_no, err)` | `move_page(int, int)` |
| `dpdf_editor_rotate_page(ed, page_no, angle, err)` (relative) | `rotate_page(int, int)` |
| `dpdf_editor_set_page_rotation(ed, page_no, angle, err)` | `set_page_rotation(int, int)` |
| `dpdf_editor_set_page_box(ed, page_no, box, left, bottom, right, top, err)` | `set_page_box(int, const std::string&, const Rect&)` |
| `dpdf_editor_scale_page(ed, page_no, sx, sy, err)` | `scale_page(int, double, double)` |
| `dpdf_editor_scale_page_to(ed, page_no, width, height, err)` | `scale_page_to(int, double, double)` |
| `dpdf_editor_transform_page(ed, page_no, const double ctm[6], err)` | `transform_page(int, const std::array<double, 6>&)` |
| `dpdf_editor_transfer_page_rotation_to_content(ed, page_no, err)` | `transfer_page_rotation_to_content(int)` |
| `dpdf_editor_duplicate_page(ed, page_no, before_page_no, int32_t* new_page_no, err)` | `int duplicate_page(int, std::optional<int> before_page_no = std::nullopt)` |
| `dpdf_editor_insert_blank_page(ed, before_page_no, width, height, int32_t* new_page_no, err)` | `int insert_blank_page(int, double, double)` |
| `dpdf_editor_draw_text(ed, page_no, text, x, y, size, font, r, g, b, err)` | `draw_text(int, const std::string&, double, double, double size = 12, const std::string& font = "Helvetica", const std::array<double, 3>& color = {0, 0, 0})` |
| `dpdf_editor_append(ed, source, page_nos_or_null, count, before_page_no, import_outline, outline_item_or_null, err)` | `append(const Source&, const AppendOptions& = {})`; `AppendOptions{page_nos, before_page_no, import_outline = true, outline_item}` |
| `dpdf_editor_overlay_page(ed, page_no, source, source_page_no, over, fit, ctm_or_null, crop, expand, err)` | `overlay_page(int, const Source&, int, const OverlayOptions& = {})`; `OverlayOptions{over = true, fit = false, ctm, crop = false, expand = false}` |

Behaviour (spec §11 has it in full):
- Page numbers are 1-based and resolved at the call (`ANY_GENERATION` stays inside the C layer). A number outside
  `1 … page_count` (a position: `… page_count + 1`, which appends) is `INVALID_ARGUMENT`, checked first, as Python's
  `IndexError` (D7). What the engine refuses is `INVALID_EDIT`; `read_only` refuses every edit.
- The other document of `append`/`overlay_page` is a `Source` (its own password); `page_nos` NULL is every page,
  a non-NULL empty list is nothing (Python's "an empty selection leaves the document alone"); C++ passes a dummy
  non-NULL pointer for an empty vector so that `data() == nullptr` cannot turn into "every page".
- `fit` with a `ctm` is `INVALID_ARGUMENT` before anything, as Python's `ValueError`.
- `scale_page_to` reads the media box, then scales: two calls under the lock, as the Python method.

## 3. What was run

| Run | Result |
|---|---|
| `c_consumer` (slice + docinfo + editor) | 600 rows, 0 failures (499 + 101) |
| `sdk_conformance` | 600 rows + closed, 0 failures |
| Row bite: eight expectations changed in a scratch copy of `editor.tsv` (a dropped outline destination's page, the detached structure element, a preserved page label, a scale, `duplicate_page`'s returned number, `unchanged` on an edit that did change, B43's `is_modified` after a refused `draw_text`, the imported outline's row count) | C: 8 failures, C++: 8 failures, exactly those rows |
| ctest `build-native` | 12/12 |
| ctest `build-py` (rebuilt) | 20/20 |
| `cargo test --locked` (1.100.1, `DOCLING_PDF_LIB_DIR=/tmp/step3b1/build-native`) | all suites ok |
| `uv run pre-commit run --files <changed files>` | passed |

Expected values were found with exploratory rows in `/tmp/step4e2a/conf` (outside the repo) and a small SDK probe
(`/tmp/step4e2a/probe/p.cpp`) for the page texts and outline titles, then checked against the fixture source
(`make_fixtures.py`): e.g. `fit` places `pages.pdf`'s word at x 20 × 612/200 = 61.2, `expand` with a 700 pt shift
gives a 900 pt media box, removing `docinfo.pdf` page 1 drops two of its four named destinations.

Not run (L40): no sanitizer (no new owner, handle or lock: the edits are calls under the existing engine lock), no
full pytest, no Python conformance test (Python does not read `editor.tsv`; the C ABI change is additive), no corpus.

## 4. Deviations and choices for the host

- **D7. A page number out of range is `INVALID_ARGUMENT` for edits too**, as `page(n)` (D4) and as today's Python
  (`IndexError` before the native call). The scoping's §3.6 lists "page out of range" among refused edits; the
  category is this step's choice. Side effect: the C layer checks before the engine, so an out-of-range `remove_page`
  or `move_page` no longer turns `is_modified` true (the engine's B43 path is not reached; the engine is unchanged).
  The page of the *other* document past its last stays `INVALID_EDIT` (the engine's and legacy Python's category).
- **D8. C++ `AppendOptions` and `OverlayOptions`** carry Python's keyword parameters (designated initializers, the
  plan §7.1 sketch's shape: `ed.append(src, {.page_nos = {{1, 3}}, .outline_item = "Appendix"})`); the other edits
  take positional parameters with Python's defaults.
- **D9. C++ `before_page_no = std::nullopt` is `page_count() + 1` read just before the edit**: plan §10 lets no
  insertion sentinel cross the ABI, so "at the end" is two calls; a concurrent page-list change between them is
  refused by the range check or lands before the new last page. The C ABI always takes an explicit position.
- **D10. Test mechanism.** `unchanged` is a third expected token of the `edit` verb (scoping b12 named a verb): it
  compares the written bytes and the page count with a second editor opened the same way (writes are deterministic,
  scoping probe 1), so it needs no repeated edit. `do=op:arg:…` options apply edits after the open, so the existing
  verbs (`geometry`, `text`, `f64`, `rows`, `raw`, `info`, `output`, …) read the edited document; the file `-` is an
  empty editor. These are the only runner additions; no new verb.
- **D11. `duplicate_page` and `insert_blank_page` return the new page's number** (Python returns a page view of it;
  page views are not in 4e.2a, §6).

Other deviations:
- Python's `add_blank_page`, `add_page`, `insert_page` and `merge` are not added: `insert_blank_page` and `append`
  cover them (the latter two take page views in Python). The `"#rrggbb"` colour form stays Python's.
- `crop` has a status row and a text row only: no fixture has content outside a source page's crop box.
- The other document's page past its last: the engine's message names the 0-based index ("page index 2 is out of
  range for a document of 2 pages"). On that error path only, the C layer counts the source's pages
  (`dpdf_page_count`) and names the 1-based number ("page_nos 3 out of range; the source has 2 pages"), so a
  successful call pays no extra parse.

## 5. Findings

- **Introduced:** one, fixed in the step: the engine's 0-based index in the message above would have reached the
  1-based API (U8, spec §1.1). Fixed in the C layer (`other_pages_edit`).
- **Pre-existing:**
  - B43, now visible through the new API: a refused `draw_text` (unknown font, size, colour, non-WinAnsi text) or
    `overlay_page` (a source page past the last) turns `is_modified` true on an unmodified editor; bytes and page
    count unchanged (rows marked). Documented in spec §11, not fixed.
  - Observed, not investigated: duplicating `docinfo.pdf` page 2 before page 1 with `preserve_page_labels` gives the
    copy the label "1" (the engine's `splice_page_labels`); no row asserts it. Legacy behaviour, unchanged.
- **Upstream:** none.

## 6. Open decisions

None for the user. For the host: **where the page views go.** L99 keeps Python's page views (`get_page` →
`PdfEditorPage`, with a generation) as the only handles, but no 4e sub-step names them, so `STALE_HANDLE` is still
not produced (spec §1.3 now says so). They fit 4e.2b next to "page boxes without decode", which is what a view reads.
