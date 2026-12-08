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

## Hand-over (for agent 3, annotation table)

**State.** Branch `docling-pdf` at the test(parity) commit after `2036ddd`, tree clean, nothing pushed. The in-tree
`docling_pdf/_native.cpython-315-darwin.so` and `libdocling_pdf.dylib` are **restored to the originals**
(sha1 `da3f5aba…`, `8cfd01fb…`; copies in `/tmp/step5c2/orig/`), so they are stale against the source:
`/tmp/step5c2/check.sh swap` before any Python test, copy the originals back at the end. Nothing is half done.

**Build dir, reusable.** `/tmp/step5c2/build` (current at `2036ddd`); `/tmp/step5c2/check.sh
build|swap|ctest|rows|cargo|py <files>` as before; `/tmp/step5c2/T.txt` the 12 editor/compat files. Rust 1.75:
`PATH="$HOME/.rustup/toolchains/1.75.0-aarch64-apple-darwin/bin:$PATH"`, `CARGO_TARGET_DIR=/tmp/step5c2/cargo-target-175`.
Bindgen: hand-edit `bindings.rs`, then check with `/tmp/step5c2/bindgen.sh` after recreating the container
(`docker run -d --name step5c2-bindgen --memory 2g --platform linux/arm64 ubuntu:noble sleep infinity`, then
`apt-get install -y bindgen rustc rustfmt libclang-dev libc6-dev`, 0.66.1; removed). Stubs and hooks as before
(`pre-commit run --all-files` passes at the tip).

**Parity.** `/tmp/step5c2/run_parity.sh` (rebuild `/tmp/step5c2/pkg-tip` first:
`rsync -a --exclude __pycache__ docling_pdf /tmp/step5c2/pkg-tip/` after a swap); `offset-docs.txt` lists the 41
rotated or offset regression documents; `parity_selfcheck.py file.pdf [page]`.

**Baselines at the tip.** ctest 14/14; C and C++ conformance 1,147 rows, 0 failures; Python conformance 1,171;
`cargo test` 27 (1.100.1 and 1.75); **201 public `dpdf_*` + 1 private**. Full suite not run (L40).

**For agent 3.** The annotation table's page-frame rect is `page_storage::to_page_frame_point` on both corners,
ordered: the C converters' `map_rect` (`docling_pdf.cpp`, after `dpdf_page_box`) already does it, so the parser
rows can reuse it and parity §4 item 4's "page-frame rect equals `from_user_space(raw)`" holds by construction.
`offset_crop.pdf` page 2 has one URI link at user `100 300 200 320` (page frame `240 350 260 450`) for rows.
