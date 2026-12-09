# Step 5c part 2 — implementation report

**Scope:** `review/step5c-part2-scoping.md` §7 (five serial agents, 11 commits), with the owner's answers L217
(Q69–Q73). Each agent adds its section and a hand-over; the gate agent adds the part's summary.

---

## Agent 1 — the one Python editor (commits 1–3)

**Status: commits 1 and 2 done; commit 3 was half done (saved as a patch) and is finished by agent 1b below.**

### Commits

| Commit | What |
|---|---|
| `ba7383e` refactor(python) | `docling_pdf.PdfEditor` becomes a subclass of the native editor plus the source forms (path, bytes-like, stream, `Source`, another editor; `password=` for the non-`Source` forms; the same for `append`), `write(target)` and `add_image` / `from_images` (Pillow). The v7 layer (`pdf_editor.py`, `_pdf_document.py`, `pdf_errors.py`, `_pdf_output.py`) moves to `compat/pypdf/` (`_editor`, `_document`, `_errors`, `_output`) as the shim's private base. D5 (L190): the leading page-number arguments of the native editor calls are positional (`native.cpp`, stub regenerated). Live-bug tests (`tests/test_unit_python_editor.py`, 7 tests). The v7-shape tests are re-pointed at the private base. `PdfExtractionMode` leaves the package; both benchmark scripts use the one editor |
| `acddfac` refactor(compat) | `compat.pypdf` calls the one editor and its native page views directly: one 0/1 translation, at compat's boundary. The read adapters the shim needs move into `compat/pypdf/_compat.py` and `_page.py`; the reflective page-edit calls and the dead bookmark branch are not carried over. One error family (Q69). New `test_compat_reader_password_forms` (part 1 candidate 5) and `test_page_numbers_cross_one_translation`. The private base is now dead code that only the v7-shape tests import |

### What ran

| Check | Commit 1 | Commit 2 |
|---|---|---|
| Build (`/tmp/step5c2/build`, Python module, C API, threaded tests) | ok | no C/C++ change |
| ctest | 14/14 | (same binaries) |
| C and C++ conformance | 1,100 rows, 0 failures each | (same) |
| `cargo test` 1.100.1 | 27 passed | (same) |
| Python tests | the 13 touched files incl. `test_unit_native_conformance.py`: all pass | the 12 touched files: **315 passed** |
| `pre-commit` on the changed files (`UV_NO_SYNC=1`) | all hooks pass | all hooks pass |
| Public `dpdf_*` | 199 + 1 private (no C change) | same |

### Output differences

- **Parser output: none** (no engine or C API change; L139, L143).
- **The shim (`compat.pypdf`):** the scoping's D2 probe (`/tmp/step5c2/d2probe.py`, `d2b.py`) gives the same output
  as before on every call, except the error class and message of a refused password (`PdfPasswordError: Failed to
  load document with key <path>` → `PasswordError: PDF buffer: invalid password`). That is Q69's accepted change; the
  message is now the native one (the v7 prefix with the path is gone). No other result changed.

### Choices and small deviations (for the review)

1. **Commit 3's deletion of the v7 layer.** The scoping deletes `_pdf_document.py` and the v7 `pdf_editor.py` in
   commit 2. The v7-shape tests still import them, so commit 2 keeps them as dead code under `compat/pypdf/` and
   commit 3 deletes them with the tests' move; each commit stays green.
2. **Native error classes carry class defaults** (`_category` per subclass, `_page_number = None` on `Error`;
   `native.cpp`), so an error raised from Python (`dp.UnsupportedError("…")`) has `category` and `page_number`.
   Python only; needed because the shim and `write` now raise the native classes.
3. **Package exports** `PdfEditorPage`, `Picture` and `EncryptionAlgorithm` (the one editor's own types; compat may
   use public names only).
4. **`open()` leaves the editor.** The native editor cannot reopen in place (a nanobind object is constructed once);
   a new `PdfEditor(source)` replaces it.
5. **Which v7 conveniences leave with the v7 editor (owner/host to confirm).** Per scoping §3.1.2 the one editor is
   the native editor plus source forms, `write` and Pillow, so these go: the dict reads (`metadata`, `outline`,
   `named_destinations`, `open_destination`, `page_labels`, `encryption`, `permissions`, `attachments`, …; now
   `info()` tables, or `compat.pypdf`), `extract_text` / `PdfExtractionMode` (`page(n).text(mode)`), `render_page`
   (`page(n, True).render(scale)`), `add_blank_page` (`insert_blank_page(count + 1, …)`), `merge`,
   `get_form_text_fields`, `loglevel=`, dict returns of `get_fields` / `get_object` / `trailer` / `annotations` /
   `add_annotation` (JSON text), `PdfBox` boxes (`Rect`), compat pages as `overlay_page` / `insert_page` sources and
   `PdfEditor(source=reader)` (a native view or the reader's bytes instead), **`encrypt`'s `allow_*` keywords and
   algorithm strings** (the native `permissions` bits and `EncryptionAlgorithm`), and **`"#rrggbb"` colours**.
   The last two are worth a look: spec §1.9 says "the `allow_*` names stay in the Python layer, b7", and Python has no
   `DPDF_PERMIT_*` constants, so a Python user now writes raw `/P` bits. Keeping `allow_*` on the one editor is a
   small Python convenience (~30 lines); it is not added here (scope), the host may decide.
6. **A page of a closed compat reader** refuses every read with `ClosedError` (it was `PdfEditError`, UNKNOWN); the
   native view alone would still read, since it holds its own handle.

### Deletions (L60, L168)

None committed yet. Planned in commit 3 (the patch): the four v7 files under `compat/pypdf/` (reason: the second
editor, removed by L184 (2); the shim no longer uses them since `acddfac`); `test_all_editor_parameters_are_keyword_only`
and `test_editor_rejects_positional_and_zero_page_arguments` (reason: they assert the opposite of D5, L190; positional
page numbers and the refused page 0 are now `test_page_numbers_are_positional_and_one_based`). Every other deletion in
commit 3 needs its reason (covered by an `editor.tsv` / `editor4f.tsv` row and only the v7 shape left).

### The D2 list (scoping §3.1.3) as implemented

- **Works today:** every call in the scoping's "works today" table still works with the same result (D2 probe, above).
  Tests that exist: the ones the table names (all pass at `acddfac`), plus the new
  `test_compat_reader_password_forms`. **Still to write (commit 3):** `test_compat_document_reads`,
  `test_compat_page_reads`, `test_compat_writer_document_edits`, `test_compat_writer_annotations`.
- **The 22 gaps, deferred (Q70; one backlog row for the host):** (1) `metadata["/Title"]`, (2) `metadata.title`,
  (3) `.author`, (4) `.creation_date` (pypdf's `DocumentInformation`); (5) `metadata` without `/Info` is `{}`, not
  `None`; (6) `/Trapped` and other non-text `/Info` values dropped; (7) `reader.decrypt(pw)`; (8) `outline[i].title`
  (outline objects); (9) `get_destination_page_number(item)`; (10) `get_fields()` lists terminal fields only (199
  against pypdf's 229 on `f1040.pdf`, C-1); (11) old `/Dests` names lose their `/` (C-2); (12) `page.images[i].image`
  (the shim has `to_pil()`); (13) `page["/Annots"]`, (14) `page.get(…)`, (15) `reader.trailer`, (16) `generic`
  objects (raw object model); (17) `page.compress_content_streams()`, (18) `writer.compress_identical_objects()`;
  (19) `writer.update_page_form_field_values(page, fields, auto_regenerate=)`; (20) `writer.remove_images()`,
  (21) `remove_text()`; (22) the `writer.metadata = …` / `writer.page_mode = …` setters. Each failed the same way in
  docling-parse 7.28.0's shim.

### Backlog candidates (L42)

1. **Python has no `DPDF_PERMIT_*` constants** for `encrypt(permissions=)` (introduced by the one editor dropping
   `allow_*`; see choice 5). Small; the host decides whether it lands in part 2.
2. **A file source's load error says "PDF buffer: …"** (the native message names a buffer for a path). Pre-existing,
   cosmetic.
3. The scoping's C-1 and C-2 (`get_fields` terminal only; `/Dests` key spelling): pre-existing, upstream shim; part
   of the deferred gaps row.

---

## Agent 1b — the one Python editor, finished (commit 3, in two commits)

**Status: done.** Commit 3 of the scoping's split landed as two commits; agent 1's patch
(`/tmp/step5c2/commit3-wip.patch`) was the start, checked and corrected (one mangled line,
`first.get_object()` → `er.obj(first, )`; several `er.size`/`er.box` applied to compat boxes).

### Commits

| Commit | What |
|---|---|
| `a94e8cc` test(editor) | The host correction (L219) and the test migration. The public editor gets back `open(source, *, password=None)` (a private native `_reopen` swaps the document under the editor's lock; the old document is closed, its views keep their own reference and read it, as after `close()`), `encrypt`'s `allow_*` names (b7; `permissions=` or the names, not both), the `"#rrggbb"` colour (`draw_text`, `add_outline_item`, `update_outline_item`), and `add_table_of_contents`'s page-size conversion (L129, as `add_image` had). An `append` with `page_nos=[]` opens no source again (v7 behaviour; commit 1 had lost it). One test each in `test_unit_python_editor.py`. The v7-shape tests run on the one editor (`tests/editor_reads.py`) or on `compat.pypdf`; the four D2 tests; the four v7 files deleted; three stale C++ comments that named `pdf_errors` corrected |
| (this commit) docs | `add_uri`, `remove_links`, `get_form_text_fields` back on the public editor (choice 1 below) with a test; `add_radio_group`'s `nb::sig` made the page number positional (the binding already was; D5's stub was wrong); `README.md` (editor example, migration notes incl. the Q69 `pdf_errors` map), `docs/editing.md` and `docs/editing/*.md` (v7 shapes: `extract_text`, `render_page`, `metadata`, `outline`, `PdfBox`, `PdfImage` on the editor, `pdf_errors` names), spec §1.3, §1.5, §1.9 (D5 positional page numbers; a bullet for the Python editor), §11's intro; this report |

### What ran

| Check | `a94e8cc` | docs commit |
|---|---|---|
| Build (`/tmp/step5c2/build`) | ok | ok (`nb::sig` change) |
| ctest | 14/14 | 14/14 |
| C and C++ conformance | 1,100 rows, 0 failures each | same |
| `cargo test` | not run (no Rust or header change) | not run |
| Python: the 12 editor/compat files + `test_unit_native_conformance.py` | **1,456 passed, 1 skipped** | **1,457 passed, 1 skipped** |
| `pre-commit` on the changed files (`UV_NO_SYNC=1`, incl. mypy) | all hooks pass | all hooks pass |
| Public `dpdf_*` | 199 + 1 private (no C change) | same |

The 12 files: `test_regression_locale_safety`, `test_unit_acroform_widgets`, `test_unit_pdf_compat`,
`test_unit_pdf_editor`, `_navigation`, `_render`, `_safety`, `test_unit_pdf_form_appearances`,
`test_unit_pdf_output`, `test_unit_signed_form_json`, `test_unit_python_editor`, `test_unit_native_editor`
(333 tests; the rest is the 1,124 conformance rows). The doc snippets of `docs/editing.md` and `rendering.md` were
run once by hand.

### Output differences

- **Parser output: none** (no engine, C API or header change; L139, L143).
- **Python errors (Q69, accepted):** where the v7 editor raised `ValueError` / `IndexError` / `KeyError` /
  `PdfWriteError` for a refused argument, the one editor raises the native class: a page number out of range, a
  bad scale, an unknown page size, a NUL in a password, `PdfEditor(read_only=True)` without a source, a missing
  field name in `get_pages_showing_field`, `write("")` → `InvalidArgumentError`; a wrong-length `ctm` or a
  non-number outline `top` → `TypeError` (nanobind). The tests now expect these.
- **`compat.pypdf`:** no change from this agent (the D2 tests pin today's results).

### Choices (for the review)

1. **`add_uri`, `remove_links`, `get_form_text_fields` restored (host may veto).** Spec §11 lists them in the
   same sentence as `"#rrggbb"`: "Python's conveniences `remove_links`, `get_form_text_fields`, `add_uri` (on
   `add_annotation`, 4f) and `"#rrggbb"`"; L219 restored `"#rrggbb"` from that sentence, so the same reading
   keeps these three (about 25 lines; v7 signatures with the page number positional). Not restored, as no spec
   line keeps them: `add_attachment(data=str)` (the native takes bytes; compat still takes `str`),
   `set_page_box(bounds=Rect)`, compat pages and readers as editor sources, algorithm strings in `encrypt`
   (`EncryptionAlgorithm`; compat keeps pypdf's names), `extract_text`, `render_page`, `add_blank_page`,
   `merge`, `loglevel=`, the dict reads (agent 1's choice 5).
2. **Views after `open()`.** v7 made earlier views stale; the native views keep their own reference to the
   old document, so they read it (as after `close()`); `get_page_no(page=old)` refuses it ("another document").
   Making them stale would need an engine change; the test states the new behaviour.
3. **`_reopen` is a private binding** (not in the stub, not in C or C++): the reopen is Python's own (spec §12).

### Deletions (L60, L168)

- `compat/pypdf/_editor.py`, `_document.py`, `_errors.py`, `_output.py`: the v7 editor layer, the second editor
  removed by L184 (2); unused by `compat.pypdf` since `acddfac`, only the old tests imported it.
- `test_all_editor_parameters_are_keyword_only`, `test_editor_rejects_positional_and_zero_page_arguments`: they
  assert the opposite of D5 (L190); `test_page_numbers_are_positional_and_one_based` covers both.
- `test_render_page_requires_named_arguments_and_integer_page_number`: `render_page` left the editor (scoping
  §3.1.2); the native page's `render` argument checks are the binding's.
- `test_insert_handle_is_stale_when_page_moves_before_python_receives_it`: it paused the v7 layer between its
  native call and its Python handle; the one editor returns the native view from one locked call, so the seam
  is gone; staleness after a page-list change stays in `test_stale_page_handle`.
- Inside kept tests: the closed compat reader as an overlay source, the view's `images` in
  `test_stale_page_handle` (the native view has none; compat's page reads them), and two redundant asserts
  in `test_editor_page_by_page_assembly` (`pdf_header`, now in `test_compat_document_reads`; page 5's width,
  in `widths`).

### The D2 list (scoping §3.1.3), final

**Works today:** one test per row, each through `compat.pypdf`, all passing:

| Row | Test |
|---|---|
| `PdfReader(...)`, `strict=`, `password=` | `test_compatibility_method_signatures`, `test_strict_reader_rejects_repaired_input`, `test_compat_reader_password_forms` |
| page sequence | `test_compatibility_page_sequence` |
| `metadata`, `xmp_metadata`, `is_encrypted`, `encryption`, `permissions`, `pdf_header` | `test_editor_inspection_uses_one_based_targets`, `test_compat_document_reads` |
| `outline`, `named_destinations`, `open_destination` | `test_integer_destination_page_is_a_zero_based_index`, `test_editor_inspection_uses_one_based_targets`, navigation tests |
| `page_labels`, `page_layout`, `page_mode`, `viewer_preferences` | `test_compat_document_reads` |
| `get_fields`, `get_form_text_fields`, `has_form`, `has_xfa`, `get_pages_showing_field` | `test_get_pages_showing_field_accepts_returned_field_dictionary`, form tests |
| `attachments`, `attachment_info`, `get_attachment`, `javascript` | `test_compat_document_reads` |
| `page.extract_text()`, layout mode | `test_editor_extraction_uses_enum_and_includes_edits` (now: through `PdfReader(editor)`) |
| page boxes, `rotation`, `user_unit`, `images`, `annotations` | `test_public_writer_copies_and_edits_pages`, `test_compat_page_reads` |
| `PdfWriter()`, `PdfWriter(path)`, `clone_from=` | `test_unsupported_writer_constructor_options`, `test_writer_write_path_result` |
| `append`, `merge`, `add_page`, `insert_page`, blank pages, `remove_page(clean=)`, `del pages[i]` | `test_positional_pypdf_workflow`, `test_remove_page_clean_controls_stray_references` |
| page edits | `test_public_writer_page_merge_positional_arguments`, `test_writer_merge_expands_transformed_media_box`, `test_writer_merge_clips_to_transformed_crop_box` |
| `add_metadata`, `set_page_layout`, `set_page_label`, `add_named_destination`, `add_outline_item(parent=)`, `set_need_appearances_writer` | `test_compat_writer_document_edits` |
| `add_annotation` (dict, `Link`, `FreeText`), `add_uri`, `remove_annotations`, `remove_links`, `add_attachment`, `add_js` | `test_compat_writer_annotations` |
| `encrypt(...)`, `write(...)` | `test_compatibility_encryption_algorithms`, `test_encryption_defaults_differ_at_the_api_boundary` |

**The 22 gaps:** deferred as one backlog row (Q70), unchanged from agent 1's list above.

### Backlog candidates (L42)

1. A file source's load error says "PDF buffer: …" (agent 1's candidate 2): pre-existing, cosmetic.
2. `set_page_box(bounds=)` refuses the `Rect` the views return (a sequence only): pre-existing native shape,
   small; the v7 editor took both.
3. `set_need_appearances_writer` on a document without a form is `InvalidEditError` (pypdf creates the form):
   pre-existing (the native editor's refusal; not checked against 7.28.0's shim); the D2 test uses a form.
4. C-1 and C-2 (agent 1's candidate 3): pre-existing, upstream shim; part of the deferred gaps row.

---

## Agent 2 — page frame (commits 4–5)

**Status: done.** Scoping §3.2, §4 items 1–3, §7 commits 4–5, with Q73 (L217 (5)).

### Commits

| Commit | What |
|---|---|
| `2036ddd` feat(api) | `dpdf_page_box` subtracts `page_storage`'s `page_frame_origin` (the turned `page_boundary` box's origin, the one the sanitator subtracted from the cells), so the five boxes are in the page frame; `pdf_outline::resolve` subtracts the turned crop box's origin, so outline, named and open points (and the editor's `info()`, Q73) are in the page frame on the crop box; `arguments` untouched. `dpdf_page_from_user_space` / `dpdf_page_to_user_space` (rect in, ordered rect out; a point is a rect with equal corners): `page_storage::to_page_frame_point` (unused until now) and its new inverse `from_page_frame_point`. C++ `Page::from_user_space(Rect)` / `(x, y)` and the `to_` twins; Python nanobind overloads (`Rect` or `x, y` → `tuple[float, float]`; `nanobind/stl/pair.h`); Rust `from_user_space`, `from_user_space_point`, `to_…`. Docstrings name the frame (header, C++, Python, Rust; `Rect`, `Geometry`, destinations, the editor's boxes and `info()`; every "cell frame" now "page frame"). `offset_crop.pdf` (`make_fixtures.py offset_crop_pdf`; only this file written, the others not regenerated); rows: `slice.tsv` (geometry on four rotations and with `page_boundary=media`; the `user_space` verb: the link check, round trips, the media-box decode), `docinfo.tsv` (outline, named, open points; raw arguments), `editor.tsv` (Q73: `info()` points in the page frame, the view's crop box raw); the verb in four runners. Spec §7 (a "Frames" paragraph, the geometry row, a converters row), §8.7 (`x`, `y`, `arguments`), §10 (fixture, `geometry` row, `user_space` verb), §11 (`info()`); plan §4's "Coordinates" line. Bindings by hand, then bindgen 0.66.1 in a container: byte-identical. Stub regenerated |
| (this commit) test(parity) | `parity.py`: geometry compared after the mapping (§4 item 1; `geom_mapped` counts the moved pages); outline points against 7.28.0's `destination.point` minus the target page's old crop origin, page sizes equal (item 2); every outline, named and open point against `from_user_space()` of its raw arguments on the target page (item 3; left and top by kind as `enums.h`, a missing left is the raw media box's left edge, read through a read-only editor view, exact). One `dest_points` line per document; `parity_summary.py` prints the three new lines; `parity_selfcheck.py` takes a page number and adds three perturbations (a box, an outline point, a destination point). This report |

### What ran

| Check | `2036ddd` | test(parity) |
|---|---|---|
| Build | ok | — |
| ctest | 14/14 | — |
| C and C++ conformance | **1,147 rows**, 0 failures each (1,100 + 47) | — |
| `cargo test` 1.100.1 / 1.75 | 27 / 27 passed | — |
| Python conformance (`test_unit_native_conformance.py`) | 1,171 passed (1,124 + 47) | — |
| Python, the 12 editor/compat files, conformance, `test_unit_page_geometry_boxes`, `_shape_boundary_origin`, `_shape_queries_page_frame`, `_structure_tree`, `_groundtruth_page` | 1,605 passed, 1 skipped (before the geometry test's update: its 3 tests failed, the expected change) | — |
| `test_regression_parse.py -k "table_of_contents or outline or destination"` | 7 passed | — |
| bindgen 0.66.1 (arm64 `ubuntu:noble` container, removed) | equal to the hand edit | — |
| `pre-commit --all-files` | all hooks pass | changed files: pass |
| `parity_selfcheck.py` | — | regression `10003567098752154021-14.pdf` p1: 14 caught; `offset_crop.pdf` p1–4: 13 each (old p1 has no shapes) |
| Parity run (render mode, 37 s) | — | below |
| Public `dpdf_*` | **201 + 1 private** (202 exported) | same |

### The parity run (one run, not the corpus; the gate runs that)

`/tmp/step5c2/run_parity.sh`: render mode on the **41 regression documents** with a rotated page or a raw crop or
media box not starting at 0 (`/tmp/step5c2/select_offset.py`; 296 pages), and on `offset_crop.pdf` (4 pages). The
venv is part 1's (`/tmp/step5c1/venv-parity`, docling-parse 7.28.0); the tip's package in `/tmp/step5c2/pkg-tip`.

| Check | Regression, 41 documents | `offset_crop.pdf` |
|---|---|---|
| Geometry boxes after the mapping | **153 pages mapped** (the scoping's 153), 0 differ | 4 mapped, 0 differ |
| Outline points vs 7.28.0 after the mapping | 443 items: **33 equal after the shift** (the scoping's 33), 410 equal unshifted, 0 defects | 1 equal after the shift |
| Destination points vs `from_user_space(arguments)` | 37 checked, 0 defects | 3 checked, 0 defects |
| Every other table, render, crop, scale 2 | equal | equal |

### Output differences

- **Allowed (plan part 2, L197, L202, Q73):** the `geometry` boxes and the destination points, both equal to 7.28.0
  after the documented mapping (above). Conformance rows that changed value: `content.pdf` page 2's `media`, `crop`,
  `bleed`, `trim`, `art` (crop `10 20 600 780` → `0 0 590 760` …), `editor.tsv`'s `set_page_box crop` row (`10 10
  300 400` → `0 0 290 390`); `test_unit_page_geometry_boxes.py` expects the page frame.
- **Audit-1's classes, unchanged:** 1 (XMP, 19 documents), 2 (raw link URIs, 8 rows in 1 document; `link_check.py`
  not rerun), 4 (`ga-drivers-manual-2023-2024.pdf` page 4, the old model's image limit), 5 (`rotation` vs `angle`,
  39 pages).
- **Anything else: none.**
- **Stored reference data: none changed.** The groundtruth record's `"crop"` is read from the truth only, as the eps
  basis (width and height, unchanged by the shift); a regenerated record would now hold the page-frame crop box.

### Choices (for the review)

1. Round trip: the turn goes through the engine's `rotate_inplace` (sine and cosine of `M_PI · angle / 180`), the
   same code as the cells, so `from_user_space(raw /Rect)` equals the parser's link box exactly. The cost: a round
   trip is within about 1e-13, not exact, on 90/180/270 pages (`100.00000000000003`); the rows use tolerance 1e-9
   and the spec says so. Exact turns would make the converter differ from the cells by the same noise.
2. Rust's point calls are `from_user_space_point` / `to_user_space_point` (scoping §3.2.2); the private `map`
   helper takes the C function as an `unsafe extern "C" fn` type (builds on 1.75).
3. The `user_space` verb's `round` direction is `from(to(v))`; C maps a point as a rect with equal corners, the
   other three runners through their point calls.
4. `parity.py` reads the raw media box left edge (a missing left) from a read-only editor view: `to_user_space`
   of the page-frame media box would add the turn's float noise on rotated pages.

### Deletions (L60, L168)

None.

### Backlog candidates (L42)

1. Turns by 180/270 leave float noise in every turned value (`499.9999999999999` for a crop box width of 500):
   pre-existing (7.28.0 gives the same values; parity is equal), from `rotate_inplace`'s `sin(M_PI)`.

---

## Agent 3 — annotation table (commits 6–7)

**Status: done.** Scoping §3.8, §3.3.2, §4 item 4, §7 commits 6–7.

### Commits

| Commit | What |
|---|---|
| `f1c2b69` feat(api) | One reader, `read_annotation_rows` (`src/parse/qpdf/annots.h`): every dictionary in `/Annots`, in order, with its position (`index`), `/Subtype` and the raw `/Rect` as stored (NaN where missing or not a number). The parser's table (`DPDF_TABLE_ANNOTATIONS` = 15, `Page.annotations()`) adds `x0 … y1`, both corners through `to_page_frame_point`, ordered; the editor view's `dpdf_page_view_annotation_table` (`PdfEditorPage.annotation_table()`) gives the same rows without the page-frame columns. Widgets and links get an `annotation` column (the row's `index`; -1 for the `/Annot` quirk). The editor's JSON `annotations` entries get `"index"`; `compat.pypdf` strips it (`compat_annotation`), so the shim's dictionaries are unchanged. Typed classes in C++ (`AnnotationTable`, `PdfEditorAnnotationTable`), Python (`AnnotationTable`/`Annotation`, `PdfEditorAnnotationTable`/`PdfEditorAnnotation`) and Rust; `annotations.pdf` (two pages: mixed `/Annots` with a non-dictionary entry, an annotation without `/Rect`, an inverted `/Rect`; an empty page); the `annotations` verb in four runners (view rows equal, page frame equals `from_user_space(raw)`, the widget and link joins); rows in `slice.tsv`, `editor.tsv`, `editor4f.tsv`, `docinfo.tsv`. Spec §8.4, §8.5, §8.13, §10, §11; `docs/editing.md`, `docs/editing/annotations-and-attachments.md`. Parity §4 item 4 in `parity.py` (`annotation_defects`: positions, editor rows, page frame, widget and link subsets), `parity_summary.py`, `parity_selfcheck.py` (one perturbation per check). Bindings by hand, bindgen 0.66.1 byte-identical; stub regenerated |
| (this commit) refactor(engine) | The dead `annotations()` chain deleted (below); this report |

### What ran

| Check | `f1c2b69` | refactor(engine) |
|---|---|---|
| Build | ok | ok |
| ctest | 14/14 | 14/14 |
| C and C++ conformance | **1,189 rows**, 0 failures each (1,147 + 42) | 1,189, 0 failures |
| `cargo test` 1.100.1 / 1.75 | 27 / 27 passed | 27 / 27 passed |
| Python | conformance, `test_unit_native_editor`, compat: passed (the expected `"index"` added) | conformance + `test_unit_native_editor`: 1,235 passed; the 12 editor/compat files + conformance: 1,546 passed, 1 skipped |
| bindgen 0.66.1 (container, removed) | equal to the hand edit | — (no header change) |
| `pre-commit --all-files` | all hooks pass | all hooks pass |
| `parity_selfcheck.py` | `annotations.pdf` p1: 8 caught; `offset_crop.pdf` p2: 17; `content.pdf` p1: 19; `rotated.pdf` p1: 19 | — |
| Parity sample (render mode) | below | — |
| Search for the deleted names | — | none left in `src`, `include`, `tests`, `rust`, `docling_pdf` (only "the legacy `get_annotations()`" of 7.28.0 in spec prose and a `docinfo.tsv` comment, still true) |
| Public `dpdf_*` | **202 + 1 private** (203 exported) | same |

### The parity sample (not the corpus; the gate runs that)

53 documents, 359 pages: agent 2's 41 rotated or offset regression documents, the 11 regression documents with
`/Annots`, and `fillable_form.pdf` (`/tmp/step5c2/ann-sample.txt`).

| Check | Result |
|---|---|
| Annotation table (§4 item 4) | **266 rows on 359 pages, 0 pages with a defect** (positions, editor rows, page frame, widget and link subsets) |
| Widgets, links (rows, boxes) vs 7.28.0 | equal, except audit 1's class 2 (raw URIs: 10 rows in 3 documents) |
| Geometry after the mapping; outline and destination points | 153 mapped, 0 differ; 33 `equal_mapped` + 473 `equal`; 90 checked, 0 defects |
| Every other table, render, crop, scale 2 | equal (ga-drivers p4: class 4) |

The first sample run found an editor-rows defect on `5626934442963300514-10.pdf` p11 and p16: the parser's raw
`/Rect` came ordered (`236.612 583.236 291.567 601.023`), the file stores `[236.612 601.023 291.567 583.236]`. Cause:
on multi-page documents the threaded parser copies each page into a one-page PDF and qpdf's
`fixCopiedAnnotations` rewrites every `/Rect` (ordered, six decimals) and drops non-dictionary `/Annots` entries.
Fix (in `f1c2b69`): the rows are read from the source page under the page-buffer lock, before the copy, and handed
to the page decoder (`set_source_annotations`); the widget and link `annotation` positions map through them.

### Output differences

- **Allowed (plan part 2, L195 (4), L199):** the new annotation table and view table; the `annotation` column on
  widgets and links; `"index"` in the editor's JSON `annotations` entries (conformance rows updated:
  `editor.tsv`, `editor4f.tsv`, `test_unit_native_editor.py`). Links and widgets otherwise unchanged.
- **Audit 1's classes, unchanged:** 1 (XMP), 2 (raw link URIs), 4 (ga-drivers p4), 5 (`rotation` vs `angle`).
- **Anything else: none.** Commit 7 changes no output (dead code only).

### Choices (for the review)

1. Non-dictionary `/Annots` entries keep their position but have no row (the positions in the table skip them), so
   `index` is the position in the file's array, the same in parser and editor.
2. Widget and link boxes stay what they were (from the copied page's rewritten `/Rect`, as 7.28.0); only the rows
   and the join come from the source page. Changing the boxes would be an output change.
3. The `/Annot` (singular) quirk path gives `annotation = -1`.

### Deletions (L60, L168)

All in commit 7; every one had no caller left outside the chain itself. The document-level annotations JSON was
superseded by `DocumentInfo` (form, XMP, language, outline tables; L159–L161) and by the annotation table (L195 (4));
no C, C++, Python or Rust API reached it (B59).

| Deleted | Reason |
|---|---|
| `docling_editor::annotations()` (`docling_editor.h`) | No caller in the C ABI or any binding |
| `pdf_decoder<DOCUMENT>::get_annotations()`, `ensure_annots_loaded()`, `load_annots()`, `json_annots`, `annots_once`, their initialisers and comment (`document.h`) | Only caller was the editor's `annotations()` (and the concurrency test) |
| `extract_document_annotations_in_json`, `extract_acroform_in_json`, `extract_metadata_in_json` (`annots.h`) | Only caller was `load_annots()` / the editor's `annotations()` |
| The `get_annotations()` call in `tests/cpp/test_structure_concurrency.cpp` | The function is gone; the test keeps its structure and timings readers against concurrent page copies |

Kept: `extract_annots_in_json` (the page decoder's per-page JSON, part 3's D4) and `extract_language_in_json`
(used by `docling_pdf.cpp`). Also kept: the timing key `KEY_EXTRACT_DOC_ANNOTATIONS`, now never recorded, because
it is in `pdf_timings`' static key list (a removal could change the timing keys clients see; backlog 3).

### Backlog candidates (L42)

1. **Pre-existing / upstream (qpdf 12.4.2):** on multi-page documents, widget and link boxes come from
   `fixCopiedAnnotations`' six-decimal rewrite of `/Rect` (differences up to about 5e-7 against the raw rect;
   7.28.0 the same). The same call drops non-dictionary `/Annots` entries and erases an empty or non-array
   `/Annots` on the copy. The annotation table is not affected (read before the copy).
2. **Introduced, small:** the `/Annot` quirk rows (`annotation = -1`) have no fixture.
3. **Pre-existing:** `KEY_EXTRACT_DOC_ANNOTATIONS` is a timing key nothing records any more.
4. **Owner question:** `compat.pypdf` strips the editor JSON's `"index"`. Should the shim show it?

---

## Agent 4 — crop and decoded images (commits 8–10)

**Status: done.** Scoping §3.4, §3.5, §4 items 5–6, §6 item 5, §7 commits 8–10; Q71, Q72 (L217).

### Commits

| Commit | What |
|---|---|
| `e55584a` feat(api) | `dpdf_page_crop(page, x0, y0, x1, y1, scale, …)` and `dpdf_page_release_render_cache(page)`. The pixels are `render_with_config(scale, crop=rect)` with the page's eager options (defaults without an eager render; the canvas-size forms dropped). At the eager canvas size (`is_eager`, split out of `render_full`) the crop is cut from the eager image; otherwise, under the page's `crop_mutex`, a miss renders the page into the slot (one `shared_ptr` buffer, scale, size), a new scale replaces it, and the cut runs outside the lock from the image's own reference, so a replaced slot lives until the cut is done. Each slot render logs one INFO record (the count test's). The release frees it outside the lock; the page's last release frees it too; `dpdf_parser_unload` does not reach it (Q72). C++ `Page::crop` / `release_render_cache`, Python (GIL released), Rust. The `crop` verb in four runners (10 rows: two crops byte-equal to `render(crop=)`, the eager and the slot path, `/Rotate 90`, `page_boundary=media`, `MISSING_CONTENT`, three `INVALID_ARGUMENT`); C counts slot renders through the log callback (3, 3 → 1; 2 → 2; 2 → 2; release; 2 → 3; at the eager scale → 0); C++ and Python crop one page from two threads at 0.5 and 0.75 against the single-thread pixels. Spec §1.4 (the one mutable state, the slot's memory), §7 row, §10 verb; README. Parity §4 item 5 (`page_crop`, `page_crop2`) with two self-check perturbations. bindgen 0.66.1 regenerated; stub regenerated |
| `9f3180e` feat(api) | `dpdf_page_decoded_image(page, i, …)`: `decode_samples(item, 0)` (now public) and the renderer's colour step, moved out of `build_bitmap_image` into `renderer<BLEND2D>::bitmap_sample_rgba` (straight RGBA; the render premultiplies its result as before), so a render and a decoded image give a sample the same colour; a soft mask or `/Mask` is the alpha (ignored on another grid, as the renderer), a stencil the placement's fill colour. Needs `keep_bitmaps` and `renderable` or `keep_image_bytes` (`MISSING_CONTENT`); 16 bits `UNSUPPORTED` (Q71, B95), `/Lab` `UNSUPPORTED` (B94; an array space is stored as JSON text, matched by prefix), no samples `DAMAGED`. Nothing cached, no cap. C++ `Page::decoded_image`, Python `Page.decoded_image` (GIL released) and `Image.to_pil()` (`PIL.Image.frombuffer` over `pixels`, no copy, retains the image; for renders too), Rust. `decoded.pdf` (`make_fixtures.py decoded_pdf`, only this file written): an RGB image with an `/SMask`, a 16-bit gray and a `/Lab` image. The `decoded_image` verb in four runners (13 rows: size, stride, FNV-1a 64 of the pixels for Flate RGB, RunLength CMYK, the CCITT stencil, `/Indexed`, the `/SMask` alpha; DCT by size only; a parse-only page with `keep_image_bytes`; `INVALID_ARGUMENT`, two `MISSING_CONTENT`, two `UNSUPPORTED`); `test_image_to_pil`. Spec §1.3, §1.4, §8.3, §9 (a "Decoded image" part), §10; README. bindgen regenerated; stub regenerated. Closes B35 |
| (this commit) test(parity) | `parity.py --decoded-images` (render mode): `decoded_record` per page, `parity_summary.py`'s class table, a self-check perturbation; this report |

### What ran

| Check | `e55584a` | `9f3180e` | test(parity) |
|---|---|---|---|
| Build | ok | ok | — |
| ctest | 14/14 | 14/14 | — |
| C and C++ conformance | **1,199 rows**, 0 failures (+10 `crop`) | **1,212 rows**, 0 failures (+13 `decoded_image`) | — |
| `cargo test` 1.100.1 / 1.75 | 27 / 27 | 27 / 27 (rustfmt clean) | — |
| Python | `test_unit_native_conformance.py` 1,224 passed | 1,238 passed | — |
| bindgen 0.66.1 (container `step5c2-bindgen`, removed at the end) | generated, +2 functions | generated, +1 | — |
| `pre-commit --all-files` | all hooks pass | all hooks pass | all hooks pass |
| `parity_selfcheck.py` | `offset_crop.pdf` p2: 19 caught | — | `images.pdf` p1, p2: 7 each; `offset_crop.pdf` p2: 19; `annotations.pdf` p1: 10 |
| Parity, render mode | 41 offset/rotated documents, 296 pages: render, crop, scale 2 equal; `page_crop`, `page_crop2` **0 differences on 33 pages** | — | 20 documents (below), 52 pages, `--decoded-images` |
| Public `dpdf_*` | **204 + 1 private** | **205 + 1 private** (206 exported) | — |

**The crop lock's load loop (L40), once.** `test_crop_on_two_threads` at 300 rounds per thread: with the lock, pass;
with the `lock_guard` removed (rebuilt, swapped), **fail** (a scratch probe at the same scales counted 3 of 600 crops
wrong). The lock restored, rebuilt, 300 rounds pass again. The committed test runs 20 rounds; at scale 2 and 3 the
render dwarfs the race window and 300 rounds passed without the lock, so the test crops at 0.5 and 0.75.

### The decoded-image run (§4 item 6; a sample, not the corpus)

20 regression documents of at most 40 pages, chosen greedily to cover (format, colour model, bits per component) of
their encoded images: `15424333971388669153-2`, `71fcd26c-8105-4690-8958-cf10be9b9787-2`, `10017889119412695965-12`,
`5a2e3eec-f6a1-487a-9929-35f9f1661679-1`, `dln_123cd9c1…f7d9`, `11502661831409318491_002`, `11315887125936234472_013`,
`1135949864700736255-1`, `17068186561688296387-1`, `335fea0ba454ba15_0004`, `35e7191b-47ad-44a5-8120-2d87acc55d7f-10`,
`5ace00fb-1c98-4d6c-b960-314d96a69c54-7`, `5ad06a71-3db4-4b84-9e8f-adfb576db1f6-2`,
`5ad79b73-d81b-4076-83b2-b00096e59e02-6`, `8e83c3f10f9f6093_0001`, `921558209587984065-1`, `994ed640a9c152e5_0001`,
`APT002_issue_calibrated_gray_colorspace`, `bitmap-halftone-10bpp-mmr`, `bitmap-mmr` (`/tmp/step5c2/decoded-docs.txt`).
Every other table, render, crop, scale 2 and `page.crop` equal; image_px is audit 1's class 3 (98 placements on
3 pages the old model left as placeholders); XMP class 1. So the shared colour step changed no rendered pixel here
(52 pages); the gate's full render run checks the corpus.

**3,433 visible placements; 0 refused, 0 sizes differ.** 386 have no 7.28.0 Pillow image (B35), the new side decodes
all of them. Per class (filter, colour model, bits, mask); "mean" is the mean absolute difference per channel, "> 8"
the share of pixels with a channel off by more than 8:

| Class | Images | No old image | Equal | Mean | Max (RGB / alpha) | > 8 | Reason |
|---|---|---|---|---|---|---|---|
| CCITT, bilevel, 1, stencil | 2,123 | 30 | 0 | 128.8 | 255 / 255 | 100 % | 7.28.0's Pillow image of a stencil is an opaque black-and-white picture of the mask; `decoded_image` is the placement's fill colour with the mask as alpha, as the renderer draws it |
| unfiltered, bilevel, 1, stencil | 2 | 0 | 0 | 185.0 | 255 / 255 | 72.5 % | the same |
| Flate, RGB, 8 | 827 | 0 | 10 | 0.34 | 74 / 0 | 0.6 % | 7.28.0 re-encoded Flate samples as lossy JPEG (`get_image_as_bytes`); the new pixels are the samples |
| Flate, gray, 8 | 1 | 0 | 0 | 0.04 | 19 / 0 | 0.0 % | the same |
| unfiltered, RGB, 8 | 39 | 0 | 27 | 5.71 | 24 / 0 | 95.6 % | the same (the encoded image of these raw samples is a JPEG re-encode) |
| Flate, RGB, 8, /SMask | 28 | 0 | 0 | 61.4 | 0 / 255 | 100 % | RGB equal; the soft mask is now the alpha (7.28.0: opaque) |
| JPX, RGB, 8, /SMask | 2 | 0 | 0 | 33.5 | 0 / 255 | 53.4 % | the same |
| DCT, RGB, 8, /SMask | 2 | 0 | 0 | 5.6 | 0 / 255 | 9.6 % | the same |
| DCT, CMYK, 8 | 8 | 0 | 0 | 122.5 | 255 / 0 | 100 % | the renderer's CMYK conversion (press model, the Adobe inverted convention) against Pillow's naive CMYK → RGB of the raw JPEG (e.g. Pillow black, new 35 31 32) |
| JPX, CMYK, 8 | 2 | 0 | 0 | 8.2 | 60 / 0 | 93.9 % | press model against Pillow's formula (no inversion question) |
| DCT, other, 8 | 1 | 0 | 0 | 100.0 | 224 / 0 | 99.3 % | a non-device colour space (model `other`, not examined further): the new side converts it as the renderer does; Pillow showed the raw component as gray (197 against 94) |
| DCT, RGB, 8 | 25 | 0 | 25 | 0 | 0 / 0 | 0 | equal (both libjpeg) |
| DCT, gray, 8 | 1 | 0 | 1 | 0 | 0 / 0 | 0 | equal |
| JPX, RGB, 8 | 14 | 0 | 14 | 0 | 0 / 0 | 0 | equal (both OpenJPEG) |
| JPX, other, 8 | 2 | 0 | 2 | 0 | 0 / 0 | 0 | equal |
| Flate, other (`/Indexed` …), 8 | 165 | 165 | — | — | — | — | no 7.28.0 image (B35) |
| unfiltered, other, 1, /SMask | 97 | 97 | — | — | — | — | the same |
| unfiltered, other, 4 | 59 | 59 | — | — | — | — | the same |
| CCITT, gray, 1 | 15 | 15 | — | — | — | — | the same |
| Flate, gray or other, 1 | 12 | 12 | — | — | — | — | the same |
| JBIG2, gray, 1 | 2 | 2 | — | — | — | — | the same |
| others (unfiltered other 8, Flate other 4, Flate other 8 /SMask, unfiltered gray 1) | 6 | 6 | — | — | — | — | the same |

ICC-based images are counted under their device model (the encoded image's colour model; the profile is ignored on
both sides, B94). No 16-bit and no `/Lab` image in the sample (the static scan of §6 item 5 found none either); Q71's
refusal is proven by the `decoded.pdf` rows.

### Output differences

- **Crops: none** (10 rows in four runners byte-equal to `render(crop=)`; parity `page_crop`/`page_crop2` 0 of 33).
- **Decoded-image colours (allowed, L195 (5), L139):** the table above; the 16-bit refusal (allowed, Q71).
- **Rendered pixels: none** (the colour step moved, not changed; renders equal on 52 + 296 pages and in every
  `render`/`pixel` row).
- **Anything else: none.**

### Choices (for the review)

1. `crop`'s config is the eager `RenderConfig` with `scale` set and the canvas size cleared; a page without an eager
   render uses the defaults. The slot key is the scale (the options are the page's, fixed).
2. The slot's old buffer is dropped before a new render (peak: one slot, not two), unless a crop still holds it.
3. `decoded_image` reads the colour space for `/Lab` from the item's stored text (a JSON dump for array spaces).
   A failure of `decode_samples` (any codec) is `DAMAGED`; an unknown colour space falls into the renderer's
   generic channel reading, as the render does.
4. `Image.to_pil()` returns `object` in the stub (nanobind); the tests annotate it `Any`.
5. The C runner's existing `checksum()` is not FNV-1a (its offset basis lacks a digit); the `decoded_image` verb
   computes FNV-1a itself so the four runners agree.

### Backlog candidates (L42)

1. **Pre-existing:** the C runner's `checksum()` uses `1469598103934665603` (not FNV's offset basis); harmless (used
   only for before/after equality).
2. **Pre-existing / upstream question:** on the CCITT stencils the probed pixels do not show which of 7.28.0's black
   and white matches the new alpha (both probed points opaque on the new side); renders equal 7.28.0, so the new
   side is the drawn mask. Whether 7.28.0's Pillow reading of CCITT stencil bytes used other parameters is not
   examined (L42).
3. **Introduced, small:** `/Lab` refusal has a row, no corpus case; the mask-on-another-grid case (alpha ignored)
   has no fixture.
4. **Pre-existing:** `decode_samples` gives no reason for a failure, so `decoded_image` cannot tell an unsupported
   colour space from a damaged stream (both `DAMAGED` but for `/Lab` and 16 bits).

---

## Hand-over (for agent 5, the gate)

**State.** Branch `docling-pdf` at the test(parity) commit after `9f3180e`, tree clean, nothing pushed. The in-tree
`docling_pdf/_native.cpython-315-darwin.so` and `libdocling_pdf.dylib` are **restored to the originals** (sha1
`da3f5aba…`, `8cfd01fb…`; copies in `/tmp/step5c2/orig/`), so they are stale against the source:
`/tmp/step5c2/check.sh swap` before any Python test, copy the originals back at the end.

**Build dir, reusable.** `/tmp/step5c2/build` (current at the tip); `/tmp/step5c2/check.sh
build|swap|ctest|rows|cargo|py <files>`. Rust 1.75: `PATH="$HOME/.rustup/toolchains/1.75.0-aarch64-apple-darwin/bin:$PATH"`,
`CARGO_TARGET_DIR=/tmp/step5c2/cargo-target-175`. Bindgen: `zsh /tmp/step5c2/bindgen.sh` pipes the header into a
container `step5c2-bindgen` (removed; recreate with `docker run -d --name step5c2-bindgen --memory 2g --platform
linux/arm64 ubuntu:noble sleep infinity` and `apt-get install bindgen rustc rustfmt libclang-dev libc6-dev`, 0.66.1),
then `git diff rust/docling-pdf-sys/src/bindings.rs` must be empty (drift check). `pre-commit run --all-files` takes
about 3 minutes.

**Parity, the full run (§4).** The venv `/tmp/step5c1/venv-parity` (CPython 3.15, docling-parse 7.28.0,
docling-core 2.110.0, numpy, Pillow); refresh the package first: `rsync -a --exclude __pycache__ docling_pdf
/tmp/step5c2/pkg-tip/` after a swap; `DOCLING_PDF_RESOURCES=<repo>/docling_pdf/pdf_resources
PYTHONPATH=/tmp/step5c2/pkg-tip`. Regression: `parity.py --pdf-dir tests/data/regression --out reg.jsonl --mode
render --threads 8 --decoded-images` (the decoded comparison holds every old Pillow image of a page as an array; on
the 20-document sample it added little time, 10 s in all; drop the flag if the corpus run runs out of memory and run
it on a sample), `--mode defaults --threads 4`, the bo767 sample `--mode render --threads 4`, the two class-4 pages
with `DOCLINGCORE_MAX_IMAGE_DECODED_SIZE=400000000`, `link_check.py`; `parity_summary.py file.jsonl` prints the
decoded-image class table and the `page.crop` line. Scripts: `run_parity.sh`, `run_crop_parity.sh`,
`run_decoded_parity.sh` in `/tmp/step5c2/`.

**Baselines at the tip.** ctest 14/14; C and C++ conformance **1,212 rows**, 0 failures; Python conformance file
1,238 passed; `cargo test` 27 (1.100.1 and 1.75); **205 public `dpdf_*` + 1 private** (the scoping's count). Full
suite not run (L40).

**For agent 5.** B35 closes with `9f3180e`; Q71 and Q72 are implemented as answered. The decoded-image class table
above is the input for the part report's table and the spec's colour note (spec §9 points at this report).
