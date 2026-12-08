# Step 5c part 2 — larger API: scoping

**Status:** scoping report for the implementation agents. Read-only work: no code changed, no build in the repo;
probes ran on the part 1 fix-up module out of tree (§11).
**Scope:** the plan's "Part 2 — larger API" (`docs/plans/standalone-multilanguage-bindings.md`, "Post-audit
sequence: steps 5c and 5d"), its two host readings, and the two part 1 candidates L214 carries here (legacy
`pdf_errors` categories; the legacy password path). Ledger rows used: L42, L70, L139, L143, L184 (2), L187, L188,
L189, L190, L194, L195 (4) and (5), L197, L199, L202, L204, L205, L208, L210–L216; backlog B35, B59, B97,
B99–B103. The ledger wins over this report.
**Baseline (after the part 1 fix-up, L216):** pytest 2,471 passed / 2 failed (the known launcher-cache tests) /
4 skipped of 2,477; ctest 14/14; C and C++ conformance 1,100 rows, 0 failures; Python conformance 1,124 rows;
`cargo test` 27; **199 public `dpdf_*` functions plus 1 private**.

Open points are questions for the owner in §10 (Q-1 … Q-5; the host numbers them Q69 onward). Backlog candidates
are C-1 … in §9 (the host numbers them B104 onward). Where this report proposes a shape, it is a proposal until
the owner or the host settles it.

---

## 0. Summary

- Part 2 has five changes, in the plan's order: the one Python editor (master 3.1), the page frame and converters
  (3.10), the one annotation table (3.8), `page.crop` (3.6), `decoded_image` (3.7). §3 gives each one's files,
  tests, ABI effect and risks.
- **Converters (host reading (2)):** rect and point calls, no matrix in v1. Two C functions,
  `dpdf_page_from_user_space` and `dpdf_page_to_user_space`, each on a rect (a point is a rect with zero size);
  overloads or `_point` twins in the bindings (§3.2.2). Within L197.
- **D2 list (§3.1.3):** 76 pypdf calls probed against pypdf 6.21.1, the shim today and docling-parse 7.28.0's
  shim. Every probed call that 7.28.0's shim offered works today with the same result. The 22 gaps against pypdf (metadata
  attributes and `"/Title"` keys, `reader.decrypt`, outline objects, `update_page_form_field_values`, raw object
  access, …) all failed the same way in 7.28.0's shim, so L187 lets them wait; Q-2 asks whether any should land now.
- **Part 1 candidate 5 is not a defect:** the shim, the public editor and the parser all open pypdf-written
  AES-256 "ﬁx" and RC4/AES-128 "é" files with the text password; the shim's path already goes through `Source`
  (§3.1.1). It needs only a regression test. **Candidate 2** goes away with the second error family (Q-1).
- **Measured output changes (§6):** `geometry` boxes move on 153 of 4,686 regression pages and 220 of 1,779 bo767
  pages; outline points move for 33 of 1,910 (regression) and 2 of 118 (bo767) points, the open destination for
  1 of 7; named destinations 0 of 6,900. Five allowed classes; three new points for the owner (Q-1, Q-3, Q-5).
- **ABI:** 199 + 6 = **205 public `dpdf_*` + 1 private**; one new table kind; one meaning change
  (`dpdf_page_box`); no removal (§5).
- **Split:** 5 agents, 11 commits, serial (§7). **Size:** about 5,800 added and 7,000 removed lines outside
  `docs/plans`, about 3× part 1's added lines, so the review splits after the editor (§8).
- Five owner questions (§10): the shim's error classes, the never-worked pypdf calls, 16-bit decoded images, the
  crop slot on unload, the editor's `info()` points.

---

## 1. Where the code is (shared by several changes)

| Layer | Files |
|---|---|
| Engine | `src/parse/qpdf/outline.h` (destination point `:337-350`, `get_page_frame` `:410-448`), `src/parse/qpdf/structure.h` (`get_bbox` `:545-582`: already the correct page frame, the model to copy), `src/parse/pdf_decoders/page_storage.h` (`to_page_frame_point` `:590`, frame fields `:124-126`), `src/parse/page_items/page_dimension.h` (`rotate` `:124-205`, `get_bbox` `:31`), `src/parse/pdf_decoders/page.h` (`/Annots` loop `:770-870`, `/Annot` quirk `:736`), `src/edit/annotation_ops.h` (`read` `:60-104`), `src/engine/docling_editor.h` (`annotations()` `:140,1223-1245`), `src/parse/pdf_decoders/document.h` (`get_annotations` chain `:58-221`), `src/parse/qpdf/annots.h` (`:45-180`), `src/parse/pdf_states/bitmap.h` (`decode_samples` `:673-1716`), `src/render/blend2d_renderer.h` (colour step `:2574-2760`) |
| C ABI | `include/docling_pdf.h` (page `:408-450`, table kinds `:70-84`, image `:463-468`); `src/capi/docling_pdf.cpp` (`render_full` / `cut` `:505-560`, destination rows `:303-320,712-735,811-829`, `dpdf_page_box` `:1892`, page tables `:~1960`, page view `annotations` `:~3538`). Export lists use the `dpdf_*` wildcard: no edit |
| C++ SDK | `include/docling_pdf.hpp`: `Rect` `:732`, `Geometry` `:912`, `Page` `:920-1000` (`geometry` `:939`, `encoded_image` `:977`, `render` `:985-994`), `PdfEditorPage::annotations` `:1655` |
| Python | `src/python/native.cpp` (`Rect` `:861`, `Page` `:1017-1044`, page view `:1320`, `PdfEditor` `:1343-1600`, 58 `nb::kw_only()`); `docling_pdf/__init__.py`, `pdf_editor.py` (1,135), `_pdf_document.py` (1,657), `pdf_errors.py` (116), `_pdf_output.py` (19), `_pdf_images.py` (166), `compat/pypdf/` (1,127); `_native.pyi` (regenerate as in the part 1 scoping §1) |
| Rust | `rust/docling-pdf/src/page.rs` (`Rect` `:22`, `Geometry` `:31`, `widgets`/`hyperlinks` `:140-144`, `geometry` `:152`, `render` `:224-233`, `encoded_image` `:251`), `editor.rs` (`annotations` `:433`), `info.rs` (destinations); `rust/docling-pdf-sys/src/bindings.rs` (regenerate with `bindgen.sh`, drift check) |
| Conformance | `tests/conformance/slice.tsv`, `docinfo.tsv`, `editor.tsv`, `editor4f.tsv`, `make_fixtures.py`; runners `tests/c/c_consumer.c` (3,442), `tests/cpp/test_sdk_conformance.cpp` (2,049), `tests/test_unit_native_conformance.py` (2,647), `rust/docling-pdf/tests/conformance.rs` (2,465) |
| Spec | `docs/api/spec.md` §1.3, §1.4, §1.9, §4 "Coordinates", §7, §8.3–8.5, §8.7 (line 803: destination point text), §8.9, §8.10, §9, §10 (`geometry` row line 970), §11 |
| Docs | `README.md` (migration notes `:118-135`, render `:187`, editor `:196-215`), `docs/editing.md` (199 lines, v7 shapes throughout) |
| Parity | `docs/plans/review/bench/audit-runtime/parity.py` (593), `parity_summary.py`, `parity_selfcheck.py`, `run_all.sh` |

Build and test commands: as the part 1 scoping §1 and the part 1 report's hand-overs (one build tree under
`/tmp/step5c2/` with the Python module, the C API and the threaded tests; `check.sh build|ctest|rows|cargo|swap|py`;
swap the two binaries into `docling_pdf/` only for Python tests and restore the originals at the end; Python runs need
`DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources` and `uv run --no-sync`; cargo with
`PATH="$HOME/.rustup/toolchains/1.100.1-aarch64-apple-darwin/bin:$PATH"` in `rust/`; hooks with
`UV_NO_SYNC=1 uv run --no-sync pre-commit run --files …`; bindgen 0.66.1 in an arm64 `ubuntu:noble` container).

---

## 2. Order and dependencies

Plan order: the editor (3.1) first; the page frame (3.10) before the annotation table (3.8); crop (3.6) and decoded
images (3.7) in any order. Reasons found in the code:
- The annotation table's editor rows live on the editor's page view, and the D5 positional page numbers land on the
  native editor: both build on 3.1's one editor.
- The annotation table's page-frame rect is `from_user_space()` of the raw `/Rect` (plan test), so the converter
  (3.10) must exist first.
- Crop and decoded images both edit `docling_pdf.cpp`, `docling_pdf.hpp`, `native.cpp`, `page.rs`, the four runners
  and the spec: no conflict in meaning, but not disjoint files (§7).

---

## 3. The five changes

### 3.1 One Python editor (master 3.1; L184 (2) D1, L187 D2, L190; carried: L214 candidates 2 and 5)

#### 3.1.1 What is there today

- Two public-facing Python editors: the native `_native.PdfEditor` (71 methods, typed tables, `Rect`, 1-based,
  keyword-only page numbers) and the v7-shaped `docling_pdf.PdfEditor` (`pdf_editor.py` over `_pdf_document.py`,
  2,792 lines) with dicts, `PdfBox`, `PdfImage`, `PdfExtractionMode` and the `pdf_errors` family.
- `compat.pypdf` (1,127 lines) sits on the v7 `PdfEditor`, so pages go native 1-based → `_PdfDocument` 0-based →
  `PdfEditor` 1-based → compat 0-based (audit-3 D3).
- Live bugs (through-5b "Fix before the release" 1 and 2): `dp.PdfEditor(source=editor.source())`, `open` and
  `append` reject a `dp.Source`; `copy.copy(editor).close()` closes the original. The native class already refuses
  copies (`__copy__`/`__deepcopy__` in the stub).
- Candidate 5 (legacy password path outside `Source`): **not reproduced.** `_pdf_document._source_of`
  (`:519-540`) builds a `_native.Source` with the password for every source form, and part 1's preparation lives in
  `Source`. Probe (§11): the shim, the public editor and `page_count` open pypdf-written AES-256 "ﬁx", RC4-128 "é"
  and AES-128 "é" files with the text password. Needs only a regression test through `compat.pypdf`.
- Candidate 2 (legacy `PdfEditErrorCategory` lacks `internal` and `over_limit`; mapped to `UNKNOWN`): exists only
  while `pdf_errors` exists (Q-1).
- Two compat tests assert the opposite of D5: `test_all_editor_parameters_are_keyword_only` and
  `test_editor_rejects_positional_and_zero_page_arguments` (`tests/test_unit_pdf_compat.py:115,127`). L190 approved
  positional page numbers, so these tests change (zero stays refused).

#### 3.1.2 Proposed shape

- **`docling_pdf.PdfEditor`** is the native editor plus the allowed idioms only: a Python subclass of
  `_native.PdfEditor` (nanobind allows it; no `is_final`) in a short `pdf_editor.py` (about 200–250 lines) that
  - accepts `source` as a path (`str`/`PathLike`), bytes-like, a binary stream (`.read()`), or a `dp.Source`
    (password kept), with `password=` for the non-`Source` forms; the same for `open` and `append`;
  - adds `write(target)` for a path (native `write_to_path`) or a stream (`to_bytes()` then `write`);
  - keeps the Pillow image import (`add_image` / `from_images` over `_pdf_images.py` → native `add_images`);
  - everything else is the native method as is: `page(n)` (a decoded `Page`, then `render(...)`, `text(...)`,
    `Image.to_pil()` from §3.5), `info()` (tables), typed edits.
- **D5 positional page numbers:** drop `nb::kw_only()` before page-number arguments of the native editor and
  page view in `native.cpp` (keywords still work); stub regenerated.
- **One error family:** the native `dp.Error` hierarchy. `pdf_errors.py` and its category enums are deleted
  (reason: the second hierarchy is the duplication audit-3 D2 names; native categories cover every case, including
  part 1's `internal` and `over_limit`). What the shim raises is Q-1.
- **`compat.pypdf` on the one editor:** the v7 adapters the shim needs (the dict reads of `metadata`, `outline`,
  destinations, `get_fields`, `attachments`; `PdfBox`, `PdfImage`; the text-mode mapping; the page view with
  pypdf's box properties) move from `_pdf_document.py`/`pdf_editor.py` into `compat/pypdf/` and call the native
  editor directly, so pages are converted once, at compat's boundary (0-based ↔ 1-based). The 0-based middle
  layer, the dead bookmark branch (`_add_outline_item(before=…)`, `_sibling_index`) and the reflective calls
  (`_edit_page`, `_add_field`) go. `_pdf_document.py` and the v7 `pdf_editor.py` are deleted. The shim's results
  stay byte-for-byte what they are today (the D2 list is its test).
- **Python-visible shape changes (allowed: "the shape of the Python editor", L184 (2), L187):** `PdfEditor.metadata`,
  `.outline`, `.named_destinations`, `extract_text`, `render_page`, `PdfBox`/`PdfImage` returns, `PdfExtractionMode`
  and `pdf_errors` leave the public editor; the same reads stay in `compat.pypdf` and in `info()`.

#### 3.1.3 The D2 list (pypdf calls a shim user can expect)

Probe `/tmp/step5c2/d2probe.py` (§11): each call on pypdf 6.21.1 and on `docling_pdf.compat.pypdf` (the part 1
fix-up module); `d2c.py` the same on docling-parse 7.28.0's shim. "Same" = the result matches 7.28.0's shim.
"Test" names the test that covers it after part 2 (existing name, or **new**).

**Works today, same as 7.28.0's shim (keep; one test each through `compat.pypdf`):**

| Call | Today | Test |
|---|---|---|
| `PdfReader(path \| bytes \| stream \| reader/writer/editor)`, `strict=`, `password=` | yes | `test_compatibility_method_signatures`, `test_strict_reader_rejects_repaired_input`, **new** `test_compat_reader_password_forms` (AES-256 "ﬁx", RC4 "é": candidate 5) |
| `len(pages)`, `pages[i]`, negative, slices, iteration, `get_num_pages`, `get_page`, `get_page_number`, `page.page_number` | yes | `test_compatibility_page_sequence` |
| `metadata` (dict, keys without `/`), `xmp_metadata` (str), `is_encrypted`, `encryption`, `permissions`, `pdf_header` | yes | `test_editor_inspection_uses_one_based_targets` (shim side), **new** `test_compat_document_reads` |
| `outline` (dict tree, 0-based `page`), `named_destinations`, `open_destination` | yes | `test_integer_destination_page_is_a_zero_based_index`, navigation tests |
| `page_labels`, `page_layout`, `page_mode`, `viewer_preferences` | yes | **new** `test_compat_document_reads` |
| `get_fields`, `get_form_text_fields`, `has_form`, `has_xfa`, `get_pages_showing_field` | yes | `test_get_pages_showing_field_accepts_returned_field_dictionary`, form tests |
| `attachments`, `attachment_info`, `get_attachment`, `javascript` | yes | **new** `test_compat_document_reads` |
| `page.extract_text()`, `extraction_mode="layout"` | yes | `test_editor_extraction_uses_enum_and_includes_edits` |
| `page.mediabox` … `artbox` (`.width`, `.height`, `.left`, `.bottom`, `.right`, `.top`, iterable), `rotation`, `user_unit`, `images` (`.name`, `.data`, `.to_pil()`), `annotations` (list of dicts) | yes | `test_public_writer_copies_and_edits_pages`, **new** `test_compat_page_reads` |
| `PdfWriter()`, `PdfWriter(path)` as a context manager, `clone_from=` (path or reader) | yes | `test_unsupported_writer_constructor_options`, `test_writer_write_path_result` |
| `append(path, pages=[…] \| (a, b))`, `merge(position, path)`, `add_page`, `insert_page`, `add_blank_page`, `insert_blank_page`, `remove_page(clean=)`, `del pages[i]` | yes | `test_positional_pypdf_workflow`, `test_remove_page_clean_controls_stray_references` |
| page edits: `rotate`, `rotation =`, box setters (also a pypdf `RectangleObject`), `scale`, `scale_by`, `scale_to`, `add_transformation` (tuple or pypdf `Transformation`), `merge_page`, `merge_transformed_page`/`_scaled`/`_translated`/`_rotated`, `transfer_rotation_to_content` | yes | `test_public_writer_page_merge_positional_arguments`, `test_writer_merge_expands_transformed_media_box`, `test_writer_merge_clips_to_transformed_crop_box` |
| `add_metadata`, `set_page_layout`, `set_page_label`, `add_named_destination`, `add_outline_item(parent=)`, `set_need_appearances_writer` | yes | **new** `test_compat_writer_document_edits` |
| `add_annotation(page, dict \| pypdf.annotations.Link \| FreeText)`, `add_uri`, `remove_annotations`, `remove_links`, `add_attachment`, `add_js` | yes | **new** `test_compat_writer_annotations` |
| `encrypt(user, owner, algorithm=)`, `write(path \| stream)` | yes | `test_compatibility_encryption_algorithms`, `test_encryption_defaults_differ_at_the_api_boundary` |

**Gaps against pypdf; each failed the same way in 7.28.0's shim (L187: may wait until after v1; Q-2):**

| Call | pypdf | Shim (= 7.28.0) | Note |
|---|---|---|---|
| `metadata["/Title"]`, `metadata.title`, `.author`, `.creation_date` | `DocumentInformation` | dict with keys `Title` …; `None` for `/Title`; no attributes | changing the keys would break 7.28.0 shim users; an additive dict subclass with both spellings and attributes is possible |
| `metadata` without `/Info` | `None` | `{}` | |
| `/Trapped` and other non-text `/Info` values | kept | dropped | |
| `reader.decrypt(pw)` | yes | no (password only at open) | |
| `outline[i].title`, `get_destination_page_number(item)` | `Destination` objects | dicts; no method | |
| `get_fields()` with non-terminal fields | 229 on `f1040.pdf` | 199 (terminal only) | C-1 |
| `named_destinations` keys of an old `/Dests` dict | `"/legacy"` | `"legacy"`; name-tree names too | |
| `page.images[i].image` | PIL image | `to_pil()` | |
| `page["/Annots"]`, `page.get(…)`, `reader.trailer`, `generic` objects | raw object model | none | raw object access: niche, out |
| `page.compress_content_streams()`, `writer.compress_identical_objects()` | yes | none | |
| `writer.update_page_form_field_values(page, fields, auto_regenerate=)` | yes | none (the editor's name is `update_form_field_values`) | common in pypdf form code |
| `writer.remove_images()`, `remove_text()` | yes | none | |
| `writer.metadata = …`, `writer.page_mode = …` setters | yes | read-only | `set_page_layout` works |

Out as obscure niche (L187): `PdfMerger` (gone from pypdf 5), XFA writing, incremental writes (`incremental=True`
is refused explicitly today), signatures, `visitor_*` text callbacks, `root_object_recovery_limit` (refused
explicitly).

#### 3.1.4 Files and tests

- Python: `docling_pdf/pdf_editor.py` (rewritten, ~200–250), `__init__.py` (exports), `_pdf_document.py`,
  `pdf_errors.py`, `_pdf_output.py` (deleted; `write_all` moves where `write` needs it), `compat/pypdf/*`
  (+ the moved adapters, ~400–500), `src/python/native.cpp` (kw-only page numbers), `_native.pyi`.
- Tests: the six v7-shape editor files (`test_unit_pdf_editor.py` 2,628 lines / 94 tests,
  `_navigation`, `_render`, `_safety`, `test_unit_pdf_form_appearances.py`, `test_unit_pdf_output.py`; about 280
  v7-shape references and 270 `page_no=` keywords) plus `test_unit_native_editor.py`, `test_unit_pdf_compat.py`.
  Rule per test (L60, L168, each deletion with its reason in the commit): a test of a shim-visible call moves to
  `compat.pypdf` (many already use `PdfReader`/`PdfWriter`: 127 references); a test of a Python convenience is
  rewritten on the one editor; a test whose behaviour a conformance row already pins in four languages and whose
  only Python content is the v7 shape is deleted ("covered by `editor.tsv` row …; shape removed by L184 (2)").
  New: one regression test per live bug (`Source` in `PdfEditor`/`open`/`append`; `copy.copy` refused; a page
  number crosses no 0-based layer: `editor.page(1)` and `compat` `pages[0]` name the same page after an insert),
  positional page numbers, the D2 tests above.
- Docs (L209): `README.md:118-135` (migration notes: the dict reads now live in `compat.pypdf`; errors),
  `:196-215` (the editor example uses `PdfExtractionMode` and `extract_text`); `docs/editing.md` (all v7 shapes);
  spec §1.9 (Python idioms: the source forms, `write`, Pillow), §11's Python column, `docs/api/spec.md:109-111`
  (the two hierarchies sentence).
- ABI: none.
- Risks: the largest diff of the part, mostly tests; v7 behaviour hidden in the deleted layer (e.g. `_load_errors`
  maps load failures to the v7 categories; the shim's own messages) must be kept where a shim user sees it; the
  pypdf adapters must not grow back a middle layer (keep one translation, at compat's boundary).

### 3.2 Page frame plus converters (master 3.10; L197 D13 (e), L202; closes B97)

#### 3.2.1 What changes in the engine (small)

- **`geometry` boxes:** `dpdf_page_box` (`docling_pdf.cpp:1892`) returns the stored frame S. In the page frame P a
  box is S minus the origin of the turned boundary box (`get_bbox()`, the one the sanitator subtracts and
  `page_storage::page_frame_origin` holds): subtract `page_frame_origin` from both corners. The crop box then reads
  `0 0 w h` on a crop-box decode; a larger media box can go negative (L197 (1)). One place serves all four
  bindings. Header comment (`docling_pdf.h:412`), C++/Python/Rust `Geometry` docs ("page frame").
- **Destination points:** `pdf_outline::resolve` (`outline.h:337-350`) turns and shifts by `delta` but never
  subtracts the crop origin. `structure.h:545-582` already does the full transform for structure `/BBox` values.
  Fix: `get_page_frame` also stores the turned crop box origin (it already reads `crop_bbox` after `rotate()`,
  `:446`), and `resolve` subtracts it. Outline, named and open destinations all go through this one function
  (`copy_destination`, `docling_pdf.cpp:811`), so one change covers the three tables and the editor's `info()`.
  `page_width`/`page_height` are unchanged (crop box size). B97's top-left flip `page_height − y` becomes right.
- Not touched: the raw destination `arguments` (host reading (1)); the editor's page view boxes and annotation JSON
  (U, L197 (2)); the shim's dicts (they carry only page, kind and raw arguments); structure `/BBox` (already P).

#### 3.2.2 The converters' form (host reading (2)) — proposal: rect and point calls, no matrix

- **C** (+2): `dpdf_page_from_user_space(const dpdf_page_t*, double x0, double y0, double x1, double y1,
  double* out_x0, double* out_y0, double* out_x1, double* out_y1, dpdf_error_t**)` and
  `dpdf_page_to_user_space(…)` with the same parameters. A point is a rect with `x0 == x1`, `y0 == y1`. The result
  is ordered (`x0 ≤ x1`, `y0 ≤ y1`), which matches L211/L212 (the parser orders the annotation boxes it reports) and
  makes `from_user_space(raw /Rect)` equal the parser's link box even for a `/Rect` stored reversed.
- **C++:** `Rect Page::from_user_space(const Rect&) const`, `std::pair<double, double> from_user_space(double x,
  double y) const`, and the two `to_user_space` twins. **Python:** `page.from_user_space(rect: Rect) -> Rect` and
  `page.from_user_space(x: float, y: float) -> tuple[float, float]` (nanobind overloads), the same for
  `to_user_space`. **Rust:** `from_user_space(&self, Rect) -> Result<Rect>`, `from_user_space_point(&self, f64,
  f64) -> Result<(f64, f64)>`, the same for `to_…` (no overloading in Rust).
- **Engine:** `from_user_space` is `page_storage::to_page_frame_point` (`page_storage.h:590`) on both corners;
  `to_user_space` is its inverse (add the origin, take off `delta`, turn back by `−angle`). Both on the frame the page
  was decoded with, so a media-box decode maps into its own frame (L202 (2)).
- **Why not the 6-number matrix (or both):**
  1. Callers map rects and points: Docling maps an annotation's raw `/Rect` and a destination's raw arguments into
     P; an editor caller maps a text cell's box back to U to place a link. None needs to compose transforms.
  2. A matrix hands the rect ordering and the rotation sign conventions to every caller in four languages: the
     exact class of mistake B97 is (an unshifted frame). The plan's rule "converted once, at the C ABI" points to
     one native mapping.
  3. Smaller: two C functions; with a matrix each binding would still need rect and point helpers to be usable.
  4. PyMuPDF and pdf.js expose matrices because their pages turn by any angle; here `/Rotate` is a multiple of 90,
     so rect in, rect out is exact. A matrix accessor can be added later without a break (L197 allows either).
- Round trip: with 90° turns and the test's integer values the mapping is exact; the plan's
  `from_user_space(to_user_space(v)) == v` test should use such values (or say "within one ulp").

#### 3.2.3 Tests (plan) and files

- New fixture `tests/conformance/offset_crop.pdf` (`make_fixtures.py`): four pages, crop box `50 60 550 700` in a
  larger media box, `/Rotate` 0, 90, 180, 270; an outline item, a named destination and the open action at user
  `(100, 500)` on the 90 page; a URI link at user `100 300 200 320` (master §4 row 5).
- Rows (four runners): `geometry` on each page (crop `0 0 w h`, the other boxes shifted by the same origin); a new
  verb `user_space` (`rect|point`, `from|to`, values, expected) with the round trip, the link check (raw `/Rect`
  → the parser's link box) and the media-box decode (page values move, the destination point does not, and
  `from_user_space` of the raw arguments on that page gives the point in that page's frame); `info` rows for the
  outline, named and open points (B97: top-left y 50, not −12).
- Spec: §4 "Coordinates" widened to the page boxes and destination points; §7 (the converters); §8.7 line 803 and
  §8.9/§8.10 ("page frame on the crop box"); §10 `geometry` row (line 970) and the new verb; the `Rect` docs name
  the frame. Docstrings in `docling_pdf.hpp`, `native.cpp`, `page.rs`, `info.rs`: "page frame" or "PDF user space".
- ABI: +2 functions; `dpdf_page_box` changes meaning (no signature change).
- Risks: (1) `page_frame_origin` for the stored-box subtraction must be the one the cells used (the boundary box after
  turning), not the unturned box; (2) the editor's `info()` points move too (Q-5); (3) parity's `geom` comparison
  must apply the mapping, or it reports every offset page.

### 3.3 One annotation table (master 3.8; L195 (4) D18, L199; closes B59)

#### 3.3.1 Proposed rows and columns

- **One row per dictionary entry of the page's `/Annots` array**, in array order; `index` = the entry's position in
  the array (so a non-dictionary entry leaves a gap, and every row keys back to the file). Every subtype, also those
  the parser skips today (no `/Subtype`, a `/Type` other than `/Annot`: subtype empty).
- Columns on both sides: `index` (I32), `subtype` (UTF-8, the PDF name as written, e.g. `/Link`), `rect_x0`,
  `rect_y0`, `rect_x1`, `rect_y1` (F64, the raw `/Rect` in PDF user space **as stored**, not ordered, NaN when
  missing or not a number; L199 (2), L211/L212's last sentence). Parser side also `x0`, `y0`, `x1`, `y1` (F64, page
  frame, ordered: `from_user_space` of the raw rect; NaN with no rect; L199 (3)).
- **Links and widgets as subsets:** `WIDGETS` and `HYPERLINKS` keep their rows and values (parity with 7.28.0) and
  gain one column, `annotation` (I32: the `index` of their row; −1 for a row from the non-standard page `/Annot`
  key, `page.h:736`, C-4). So "link and widget rows are the same rows" is a join on that column.
- **One reader, both sides:** a shared engine function walks a page's `/Annots` into these rows; the decoder calls
  it in `extract_page_items_from_annots` (stored in `page_storage` next to the widgets) and the editor's page view
  calls it on its live page. Same code, so the same rows and the same raw rect by construction.
- **Editor access:** `dpdf_page_view_annotation_table(const dpdf_page_view_t*, dpdf_table_t** out, err)` (+1),
  C++ `PdfEditorPage::annotation_table()`, Python `PdfEditorPage.annotation_table()`, Rust
  `PdfEditorPage::annotation_table()`. The raw JSON `annotations()` stays as the low-level read and gains an
  `"index"` member (one line in `annotation_ops.h`), so JSON entries also key back. The parser side is a page table:
  `DPDF_TABLE_ANNOTATIONS 15` via `dpdf_page_table`; typed `AnnotationTable`/`Annotation` in C++, Python, Rust.
  An editor-side table without the page-frame columns is the narrowest reading of L199 (3); the alternative, only
  the JSON's `"index"` (no new function), keeps the editor without a table and so does not give "the same rows in
  parser and editor".
- Not added (not asked): action kind, target page, `/Contents`, flags (audit-6b §2.4 lists them as later options).

#### 3.3.2 The dead chain (B59; L195 (4) supersedes L182 (3))

Delete (reason for each: superseded by `DocumentInfo` and the annotation table, L159–L161, L195 (4)):
`docling_editor::annotations()` (`docling_editor.h:140,1223-1245`); `pdf_decoder<DOCUMENT>::get_annotations`,
`ensure_annots_loaded`, `load_annots`, `json_annots`, its `once_flag` (`document.h:58-221`);
`extract_document_annotations_in_json`, `extract_acroform_in_json`, `extract_metadata_in_json` (`annots.h:45-180`);
the `get_annotations()` line of `tests/cpp/test_structure_concurrency.cpp:33` (the test keeps its structure part).
Keep `extract_annots_in_json` (used by the page decoder's `populate_json_objects` path, `page.h:308-315`, which
belongs to part 3's D4, C-3). Proof: build, and a search finds none of the names.

#### 3.3.3 Tests and files

- Plan tests: on the corpus (parity, §4) rows equal the `/Annots` dictionary entries by position; every link and
  widget row's `annotation` points to a row of that subtype with the same page-frame box; parser and editor rows
  match by `index` and carry the same raw rect; on the `/Rotate 90` page the page-frame rect equals
  `from_user_space()` of the raw rect. Conformance: a verb `annotations` (parser and editor view) on `content.pdf`
  (links, a widget), `inverted_rect.pdf` (raw rect reversed, page-frame ordered), `rotated.pdf` and `offset_crop.pdf`,
  plus a fixture page with a non-dictionary entry and a `/Dest` link (no `/A`: in the table, not in `HYPERLINKS`).
- Files: `page.h`, `page_storage.h`, a new or extended item header, `annotation_ops.h`, `docling_pdf.cpp`
  (table builder, field defs, view function), `docling_pdf.h` (+kind, +function), `docling_pdf.hpp`,
  `native.cpp`, `_native.pyi`, `page.rs`, `editor.rs`, `bindings.rs`, the four runners, spec §8 (new §8.x;
  §8.4/§8.5 gain `annotation`), §10, §11.
- ABI: +1 function, +1 table kind, +1 column on two tables.
- Risks: the decoder must not change which links and widgets it reports (parity); the stored raw rect needs NaN for a
  non-number entry (as destination `arguments`); 6b's corpus counts (11,039 editor links against 3,206 parser link
  rows) mean the table is about four times the link table on link-heavy files: memory per page, small.

### 3.4 `page.crop(rect, scale)` (master 3.6; L194 D12)

- **C** (+2): `dpdf_page_crop(const dpdf_page_t*, double x0, double y0, double x1, double y1, double scale,
  dpdf_image_t** out, err)` (rect in the page frame, as `render(crop=…)`), and
  `dpdf_page_release_render_cache(const dpdf_page_t*)`. C++ `Image Page::crop(const Rect&, double) const`,
  `void release_render_cache() const`; Python `page.crop(rect, scale)` (GIL released), `page.release_render_cache()`;
  Rust `crop(&self, Rect, f64) -> Result<Image>`, `release_render_cache(&self)`.
- **Behaviour:** the render options are the page's eager `RenderConfig` with the scale replaced (7.28.0 fixed them per
  result), defaults on a renderable page without an eager image; so the pixels are `render(RenderConfig(scale,
  crop=rect, <those options>))`. At the eager scale (the canvas-size test `render_full` already uses) the crop is cut
  from the eager image. Otherwise: lock the slot; on a miss render the page once at that scale into it (a
  `shared_ptr` buffer, so an image cut from a replaced slot is unaffected: `cut` copies anyway); cut; unlock. A crop
  at a new scale replaces the slot. `release_render_cache` empties it; the page's last release frees it. A
  non-renderable page: `MISSING_CONTENT`, as `render`.
- **Where:** `dpdf_page` (`docling_pdf.cpp`) gains `mutable std::mutex`, the slot scale and the slot image; reuse
  `render_full` and `cut` (`:505-560`). `Page` stays shareable (spec §1.4 rewritten for the one mutable state; Rust
  `Page` is `Clone + Send + Sync`, the lock is inside C).
- **Tests (plan):** pixels byte-equal to `render(crop=…)` at the eager scale and at another (a `crop` verb in four
  runners, digest against the `render` verb's); render count: each slot render logs one record, counted through the
  log callback in `c_consumer` (as part 1 counted memory releases): two crops at 3 → 1, then one at 2 → 2, then
  release and one at 2 → 3; a two-thread test (C++ and Python: two threads crop the same page at two scales, pixels
  equal to single-thread results); `release_render_cache` then a crop renders again (count).
- Spec §1.4 (memory held: one image per page, `w × h × 4`), §7 rows, §10 verb; README line 187 gains a sentence.
- ABI: +2. Output: none (L194: the pixels of `render(crop=…)`).
- Risks: two threads at two scales thrash (documented, as 7.28.0); the lock must not be held across the caller's use of
  the returned image (it is a copy); Q-4 on "freed when unloaded".

### 3.5 `decoded_image(i)` and `Image.to_pil()` (master 3.7; L195 (5) D20; closes B35)

- **Engine (~150–250 lines, audit-6d §3.3):** `decode_samples(page_images[i], 0)` at full resolution; the per-sample
  colour step moves out of the renderer's `build_bitmap_image` into one shared function (no premultiply) so render
  and decode give the same colours; soft masks and stencils become alpha (stencil: the placement's fill colour).
  Errors: no samples kept → `MISSING_CONTENT`; `/Lab` → `UNSUPPORTED`; codec error → `DAMAGED`; out of memory →
  `INTERNAL`; 16 bits: Q-3. No cap (L188), nothing cached.
- **C** (+1): `dpdf_page_decoded_image(const dpdf_page_t*, size_t index, dpdf_image_t** out, err)`, RGBA8 in the
  existing `dpdf_image_t`. C++ `Image Page::decoded_image(std::size_t) const`; Python `Page.decoded_image(i)`; Rust
  `decoded_image(&self, usize) -> Result<Image>`. Needs samples (`renderable` or `keep_image_bytes`).
- **`Image.to_pil()`** in `native.cpp`: `PIL.Image.frombuffer("RGBA", (w, h), pixels, "raw", "RGBA", stride, 1)`,
  no copy, the buffer keeps the native image alive; Pillow is a required dependency (L162). Serves rendered pages and
  decoded images alike.
- **Tests:** one verb `decoded_image` (size, pixel digest, error category) on `images.pdf` (DCT, Flate RGB, RunLength
  CMYK, a CCITT stencil, `/Indexed`) in four runners; a `to_pil()` test (mode, size, a pixel); a `MISSING_CONTENT`
  row; the side-by-side run against 7.28.0 (§4).
- Spec §9, §8.3 (drops "a rendered image of the placement is not offered (B35)"), §1.3 error uses, §1.4 (read-only,
  like `encoded_image`).
- ABI: +1. Output: decoded-image colours differ from 7.28.0's Pillow path (allowed, L195 (5)); list in §6.
- Risks: the colour step shared with the renderer must not change rendered pixels (the parity render comparison
  checks it); huge JBIG2/CCITT images allocate `w × h × 4` with no cap (as `render`; documented).

---

## 4. The parity run (the gate of the part)

**What `parity.py` gains** (every existing comparison stays; `parity_selfcheck.py` gains one perturbation per new
check; `parity_summary.py` one line per new check):
1. **Geometry after the mapping:** `compare_page` compares the new box with the 7.28.0 box minus 7.28.0's crop box
   origin (crop-box decode, which every parity mode uses). Exact float: the engine does the same subtraction.
2. **Outline points after the mapping:** `toc_old` keeps 7.28.0's `destination.point` and `page_size`; `toc_new` the
   new `has_point`, `x`, `y`, `page_width`, `page_height`; the old point minus the target page's old crop origin
   (taken from that page's old record; the target page is always in the run because every mode decodes whole
   documents) equals the new point; `page_size` equal.
3. **Named and open destination points (no 7.28.0 value):** on the new side, decode the target page with the crop box
   and check the point equals `page.from_user_space()` of the raw `arguments` point (left and top by kind, the media
   box left edge for a missing left, as `outline.h`); the same check also runs on every outline point.
4. **Annotation table (new side, as the axis-box check):** rows equal the page's `/Annots` dictionary entries by
   position (count and `index` against the editor view's table on the same file); every `HYPERLINKS`/`WIDGETS` row's
   `annotation` names a row of that subtype with the same page-frame box; parser and editor raw rects equal by
   `index`; page-frame rect equals `from_user_space(raw)`. The existing link and widget comparisons with 7.28.0 stay.
5. **Crop:** on the scale-2 pages (every 7th), `page.crop(probe box, 1.0)` and `page.crop(probe box, 2.0)` equal
   7.28.0's `get_image(scale, cropbox)` pixel for pixel. Allowed difference: none.
6. **Decoded images (a flag `--decoded-images`, render mode):** per `IMAGES` row with an old Pillow image, the new
   `decoded_image(i)` against it: size equal, mean and max absolute difference, share of pixels off by more than 8;
   grouped by filter, colour space, bits per component and mask. This is a listed difference (L195 (5)), not a pass
   or fail; the class table and examples go into the part report and the spec's colour note.

**How to run:** as the part 1 gate (a CPython 3.15 venv under `/tmp/step5c2/` with docling-parse 7.28.0,
docling-core 2.110.0, numpy, Pillow and the tip's package on `PYTHONPATH`): regression `--mode render --threads 8`
(with `--decoded-images`), regression `--mode defaults --threads 4`, the bo767 sample `--mode render --threads 4`, the
two class-4 pages with `DOCLINGCORE_MAX_IMAGE_DECODED_SIZE=400000000`, `link_check.py`. About 20 minutes.

**Pass:** only audit-1's classes 1, 2, 4, 5, part 1's accepted changes (L205, L207, L211, L212), and part 2's
allowed changes after their mapping (§6), with 0 axis-box, annotation-table and destination-point defects.

---

## 5. ABI summary

| Change | Functions | Other | Additive? |
|---|---|---|---|
| Python editor | — | Python only (`native.cpp` kw-only removal) | — |
| Page frame | `dpdf_page_box` meaning (P) | destination `x`, `y` meaning (P on the crop box) | no (meaning) |
| Converters | `+dpdf_page_from_user_space`, `+dpdf_page_to_user_space` | — | yes |
| Annotation table | `+dpdf_page_view_annotation_table` | `+DPDF_TABLE_ANNOTATIONS 15`; `annotation` column on `WIDGETS`, `HYPERLINKS`; JSON `"index"` | yes |
| Dead chain | — | engine only | — |
| Crop | `+dpdf_page_crop`, `+dpdf_page_release_render_cache` | — | yes |
| Decoded image | `+dpdf_page_decoded_image` | — | yes |

Count: 199 + 2 + 1 + 2 + 1 = **205 public `dpdf_*` + 1 private**. No status code changes, no removal, no public
struct change; `DPDF_ABI_VERSION` stays 0. `bindings.rs` regenerated in each commit that changes the header.

---

## 6. Output changes

**Allowed by the plan for part 2** (measured with `/tmp/step5c2/frame_probe.py`, §11):
1. **`geometry` boxes in the page frame** (L197): pages whose turned crop box does not start at 0: regression
   **153 of 4,686** (13 of them rotated; on 134 the media origin also differs from the crop origin, so the media box
   goes negative), bo767 sample **220 of 1,779** (24 rotated). Compared after the mapping (§4 item 1).
2. **Destination points in the page frame on the crop box** (L197, L202): outline points that move: regression
   **33 of 1,910**, bo767 **2 of 118**; open destination **1 of 7** (regression); named destinations **0 of 6,900**
   (regression) and 0 of 11 (bo767). 7.28.0's parser has no named or open points (§4 item 3).
3. **The shape of the Python editor** (L184 (2), L187): §3.1.2's list; no page output.
4. **The new annotation table** (L195 (4), L199): no 7.28.0 counterpart; links and widgets unchanged.
5. **Decoded-image colours** (L195 (5), L139): not measurable before the call exists. Expected classes from a
   static scan of every 5th regression document (93 documents, 730 image XObjects): Flate 140 (7.28.0 re-encoded them
   as lossy JPEG), DCT 407 (both libjpeg; expected close), JPX 4, CCITT 159 and JBIG2 20 (7.28.0 could not decode),
   `/Indexed` 87, CMYK 32 (press model against Pillow's formula), `/ICCBased` 28 (profile ignored on both sides),
   masked 60 (alpha now applied), 1-bit 219, 4-bit 1. The implementer's side-by-side run (§4 item 6) measures them.

**Crops:** none (L194).

**New, for the owner** (L139, L143: no agent accepts these):
1. **The shim's exceptions change class** if `pdf_errors` goes: a shim user catching `PdfPasswordError` or
   `PdfLoadError` from `docling_pdf.pdf_errors` would get `dp.PasswordError` / `dp.DamagedError` … (Q-1).
2. **16-bit images:** `decoded_image` would either refuse them or return the renderer's wrong pixels (B95); 7.28.0's
   Pillow path read them (Q-3). None in the scan above (no `bpc 16`).
3. **The editor's `info()` destination points move to the page frame too:** `info()` is the same `DocumentInfo`
   builder; L197 (2) keeps "the editor" in user space, which reads cleanest as its edits and page view (Q-5).

---

## 7. Commit split and agents

Serial commits on `docling-pdf`; each commit builds and passes its own checks (build, ctest, C and C++ conformance,
`cargo test`, the touched Python tests, pre-commit; bindings and stubs regenerated in the commit that changes the
header or the binding). Each agent stays under about 280k tokens.

**Agent 1 — the one Python editor (commits 1–3).**
1. `refactor(python)`: the v7 editor layer (`pdf_editor.py`, `_pdf_document.py`, `pdf_errors.py`, `_pdf_output.py`)
   moves under `compat/pypdf/` as the shim's private base; the public `docling_pdf.PdfEditor` becomes the native
   editor plus conveniences (source forms with `Source`, `write`, Pillow); positional page numbers (`native.cpp`,
   stub); the live-bug tests; the v7-shape tests re-pointed at the private base for now.
2. `refactor(compat)`: the private base collapses onto the native editor: one 0/1 translation at compat's boundary,
   no 1→0→1, the dead bookmark branch and reflective calls gone, one error family (as Q-1 decides); candidate 5's
   regression test.
3. `test(editor)` + `docs`: the kept v7 tests moved to `compat.pypdf` or rewritten on the one editor, the covered
   ones deleted with reasons; the D2 tests; `README.md`, `docs/editing.md`, spec §1.9/§11 (L209).

**Agent 2 — page frame (commits 4–5).**
4. `feat(api)`: `geometry` and destination points in the page frame; the converters in four languages; frame
   docstrings; `offset_crop.pdf`; `geometry`/`info` rows and the `user_space` verb in four runners; spec; closes B97.
5. `test(parity)`: §4 items 1–3 with self-check perturbations; one run on the offset and rotated documents.

**Agent 3 — annotation table (commits 6–7).**
6. `feat(api)`: the annotation table (parser and editor view, one reader), the `annotation` column, JSON `"index"`,
   typed classes, the `annotations` verb in four runners, spec §8; parity §4 item 4.
7. `refactor(engine)`: delete the dead `annotations()` chain (§3.3.2); closes B59.

**Agent 4 — crop and decoded images (commits 8–10).**
8. `feat(api)`: `page.crop` with the slot, the lock and `release_render_cache`; four languages; the counting and
   two-thread tests; the `crop` verb; parity §4 item 5.
9. `feat(api)`: `decoded_image` and `Image.to_pil()`; the shared colour step; the `decoded_image` verb; closes B35.
10. `test(parity)`: `--decoded-images` and its summary; a run on 20 documents to show it works.

**Agent 5 — gate (commit 11).** The full parity run (§4) on the tip; bindgen drift; the full suite once (L40); the
README read for every part 2 change (L209); the part report `review/step5c-part2-implementation-report.md` with the
D2 list (input to the freeze list), the decoded-image class table, the commit list; ledger closures (B35, B59, B97)
as the host directs.

**Two at once?** No pair is truly disjoint: agents 2–4 all edit `docling_pdf.cpp`, `docling_pdf.h`,
`docling_pdf.hpp`, `native.cpp`, `page.rs`, the four runners and `spec.md`, and agent 1 edits `native.cpp`, the stub
and `spec.md` §11. Run them serially. If the owner wants fewer stops, agents chain without a host stop between them;
no question in §10 blocks agents 2, 3 or 4 except Q-3 (commit 9) and Q-4 (commit 8, docs only); Q-1 and Q-2 shape
agent 1's commits 2 and 3.

---

## 8. Size and the review split (L208 (2))

| Change | Added (est.) | Removed (est.) |
|---|---|---|
| Python editor (code ~750, tests ~2,000 rewritten or moved, docs ~300) | ~3,050 | ~6,700 (2,900 code, ~3,500 tests, ~200 docs) |
| Page frame and converters | ~550 | ~30 |
| Annotation table and the dead chain | ~1,000 | ~300 |
| Crop | ~500 | ~10 |
| Decoded images and `to_pil` | ~750 | ~20 |
| **Total** | **~5,850** | **~7,050** |

Part 1 added 1,861 lines. Part 2 adds about 3.1× that, over L208's "about twice". **Split the review after agent 1:**
review 1 = the one Python editor (commits 1–3, ~3,050 added, mostly test moves and deletions); review 2 = page frame,
annotation table, crop and decoded images (commits 4–10, ~2,800 added, 1.5× part 1). Both after the part's exit
checks, or review 1 as soon as agent 1 is done (its findings then land before the others build on the editor; the
owner's few-stops wish may prefer one gate with two reviewers run back to back).

---

## 9. Backlog candidates (L42: not in scope unless the part introduces them, they block its exit, or are critical)

1. **C-1 `get_fields()` lists terminal fields only** (199 against pypdf's 229 on `f1040.pdf`), as 7.28.0's shim.
   Pre-existing (upstream shim). Q-2 decides whether D2 gaps wait.
2. **C-2 `named_destinations` key spelling:** the shim drops the leading `/` of old `/Dests` names and adds the name
   tree's, pypdf keeps the `/`. Pre-existing (upstream shim), as 7.28.0.
3. **C-3 The page decoder's `json_annots`** under `populate_json_objects` (`page.h:308-315`, `annots.h:17`): dead JSON
   of the old serializer path, not part of B59's chain; part 3's D4 (L189) removes that path. Pre-existing.
4. **C-4 A page's non-standard `/Annot` key** (`page.h:736`) feeds links and widgets that have no `/Annots` position
   (`annotation = −1`). Upstream quirk, pre-existing.
5. Part 1 candidate 5 (legacy password path): **not a defect** (§3.1.1); no entry, one regression test.
6. Part 1 candidate 2 (legacy categories): goes with Q-1; no entry if (a).
7. Seen, already recorded: `keep_image_bytes` alone also decodes every placement into render instructions (audit-6d
   §3.2, "not chased"); no new entry.

---

## 10. Questions for the owner (the host numbers them Q69 onward)

**Q-1. What does `compat.pypdf` raise?** Facts: the plan says "one error family"; today the public editor and the
shim raise `docling_pdf.pdf_errors` (`PdfLoadError`, `PdfPasswordError`, `PdfEditError` …, the port of
docling-parse's `pdf_errors`), the parser raises `dp.Error` subclasses; the legacy categories lack `internal` and
`over_limit` (part 1 candidate 2). pypdf users catch `pypdf.errors.*`, which the shim never raised. Options:
(a) delete `pdf_errors`; the shim raises the native errors (`dp.PasswordError`, `dp.DamagedError` …); the migration
note maps the old names; (b) keep the old names inside `compat.pypdf` as aliases of the native classes, so old
`except` clauses keep working. **Recommendation: (a)**: one family is the plan's text, and the module path changed in
the port anyway, so no 7.28.0 `except` clause works unchanged today.

**Q-2. pypdf calls that never worked in docling-parse's shim (§3.1.3 gaps).** Facts: 22 gaps (17 failing calls and 5 different values, the 13 rows of §3.1.3); each failed the same way
in 7.28.0's shim; all are Python-only, so adding them later breaks no ABI. L187 lets them wait. Some are short:
`update_page_form_field_values` (an alias of `update_form_field_values`), `PdfImage.image` (= `to_pil()`), the
`page_mode` setter, `reader.decrypt` for a password given late. Options: (a) defer all to after v1 and record them as
one backlog row; (b) add the four short ones now (~100 lines with tests); (c) also the metadata object (`"/Title"`
keys and attributes as an additive dict subclass). **Recommendation: (a)**, to keep part 2 to its scope; (b) is cheap
if the owner wants pypdf form users covered now.

**Q-3. 16-bit images in `decoded_image`.** Facts: the renderer reads 16-bit samples wrong (B95, after v1); 7.28.0's
Pillow path read them; none in the 93-document scan. Options: (a) refuse with `UNSUPPORTED` until B95 is fixed;
(b) return the renderer's pixels (wrong, documented). **Recommendation: (a)**: a clear error beats a silent wrong image,
and Docling falls back to a page crop.

**Q-4. "The slot is freed when the page is dropped or unloaded" (L194).** Facts: pages outlive `unload` (spec §5, the
parser's `unload` docstring); clearing the slots on unload means the parser tracks every live page of a document.
Docling's backend `unload()` drops its page, which frees the slot. Options: (a) the slot goes with the page and with
`release_render_cache()`; `unload` does not reach it; (b) `unload` also empties the slots of that document's pages.
**Recommendation: (a)**, reading L194's "unloaded" as the page's unload in Docling's sense.

**Q-5. The editor's `info()` destination points.** Facts: the parser and the editor build `DocumentInfo` with one
function, so fixing B97 moves the editor's `info()` points too; they were never user space (7.28.0: the stored frame).
L197 (2) keeps the editor in user space; its page view boxes, annotation JSON and the shim's dicts (raw arguments only)
stay there. Options: (a) `info()` follows L202 everywhere (crop-box page frame, docstring says so); (b) the editor's
`info()` keeps the old frame (a second code path). **Recommendation: (a)**.

Checked against the ledger and not asked: the converter form (host reading (2), within L197: §3.2.2); positional page
numbers against the two keyword-only tests (L190 settles it); deleting covered v7 tests and the dead chain (L60,
L168: reasons given); links staying "a `/Link` with `/A`" (parity; the other links appear in the table).

---

## 11. Probes run for this scoping

Against the part 1 fix-up module out of tree (`PYTHONPATH` = the gate's package folder under `/tmp/step5c1/`, the
in-tree `.venv`'s CPython 3.15 and pypdf 6.21.1); docling-parse 7.28.0 from the parity venv (`-I`). Scripts in
`/tmp/step5c2/`; no build, no repo write besides this report.

| Probe | Command | Time | Result |
|---|---|---|---|
| D2 calls | `python d2probe.py <repo>` | 0.7 s | 76 calls (20 fail on the shim, 17 of them work on pypdf), plus 5 value differences; §3.1.3 |
| D2 details | `python d2b.py <repo>`; 7.28.0: `python -I d2c.py <repo>` | 1 s each | metadata keys and `None`, named-destination keys, `get_fields` 229/199, `pypdf.annotations` objects accepted; 7.28.0's shim gives the same as today's on every gap |
| Passwords (candidate 5) | `python pw.py <repo>` | 1 s | pypdf AES-256 "ﬁx", RC4-128 "é", AES-128 "é": shim, `PdfEditor`, `page_count` all open with the text |
| Frame changes | `python frame_probe.py tests/data/regression/*.pdf`; the bo767 sample (`bo767-parity.txt`) | 9 s, 1 s | §6 items 1–2 |
| Image classes | `python -I img_scan.py` on every 5th regression document (93) | under 1 s | §6 item 5 |

Not checked: decoded-image pixel differences (the call does not exist yet); the crop slot's memory on long runs; the
converter round trip with non-integer values; Linux and Windows.
