# Upstream port: scoping (L191, L268)

Read-only scoping for the **Upstream port** step. HEAD `d0e5805` (branch `docling-pdf`), fork point `v7.28.0`
(`2c1d106`), upstream `upstream/main` at `a7fab1c` (15 commits). Scratch: `/tmp/upstream-port/` (a shared clone
for merge probes, the Hugging Face file lists of all nine dataset revisions, a handful of downloaded files). Nothing
in the repo was changed except this file; no build was run.

## 0. Summary

- **15 upstream commits.** 10 fix or extend the parser/renderer (#493, #494, #499, #501, #502, #503, #505, #507,
  #510, #512, #516: eleven PRs, #493 being a render PR with a benchmark part), 4 are chores (#491, #506, #514, the
  7.29.0 bump). **None of the fixes is already in docling-pdf**; docling-pdf still has the 7.28.0 code at every
  place they touch (§2).
- **The port is mostly mechanical.** A three-way merge of `upstream/main` into HEAD (`git merge-tree`, in the
  scratch clone) merges cleanly in `cells.h`'s logic, `string.h`, `stream.h`, `page_font.h`, `shape.h`, `text.h`,
  `bitmap.h`, `blend2d_renderer.h`, `page_dimension.h` (both). Real conflicts: `pdf_decoders/page.h` (#493's
  annotation-appearance block and #501, because docling-pdf moved code; one 553-line conflict region),
  `engine/docling_editor.h` and `edit.h` (#501's editor API), and four one-to-five-line conflicts
  (`render_instructions.h`, `page_shading.h`, `page_xobject_image.h`, `cells.h`). All of `app/`, `docling_parse/`,
  `src/pybind/` are deleted in docling-pdf: #501's Python/pybind changes become new public API in four languages.
- **Output changes on the reference data:** 860 of the 1,021 existing parse references change (906 files touched by
  #501 alone, where every sampled change is `rendering_mode` −1 → 0), 454 of 1,021 full-page render references change
  (#493; sampled pages move by 1 to 2 levels on up to 0.15 % of pixels, one by 74 levels), 24 PDFs and 55 pages are
  added. Details §3.
- **New public API:** #501 only (per-glyph `visibility`, the occlusion option, the editor's invisible-text list).
- **Open decisions:** Q119–Q125 (§6).

## 1. The upstream commits

Upstream's own order, oldest first. "Pin" is `HF_DATASET_REVISION` in `tests/constants.py` after the commit
(`7f1cfbf1` at `v7.28.0`). "Refs" counts files that change at that pin against the previous pin (§3 has the
whole table).

| # | Commit | What it does (plain words) | Code | Tests upstream | Output change | Pin / refs | Public API |
|---|---|---|---|---|---|---|---|
| **#491** chore | `1db2a5f` | A maintainer script that re-runs the text and render quality benchmarks against pdfium and refreshes `docs/quality_benchmarks.md`. | `scripts/benchmarking/run_quality_refresh.py` (new, 1,017 lines), `refresh_quality_benchmarks.sh`, `run_text_extraction_quality.py`, `README.md`, docs, `.gitignore` | none | no | — | no |
| **#493** feat + chore | `6f7de18` | Render fixes found by comparing all BO767 pages with pdfium: Type 7 (tensor-product) mesh shadings; CMYK JPEG colours (with a `/Decode` inversion); CCITT Group 3 decoding; JPEG and JPEG 2000 soft masks with `/Matte` removal; triangular and compound clips, text and Type 3 glyph clips kept as outlines; non-widget annotation appearances drawn in their own paint order and with their own `/XObject`s; page transparency compositing; no seams between adjacent raster strips. Plus a benchmark refresh (docs, 145 PNGs replaced by BO20/BO767 pages) and 38 new regression pages from 20 BO767 PDFs. | `blend2d_renderer.h` (+336/−88), `render_instructions.h`, `page_shading.h`, `page_xobject_image.h`, `page_image.h`, `bitmap.h`, `shape.h`, `text.h`, `stream.h`, `page.h`, `page_font.h`, `ccitt_utils.h` | 11 unit files extended (`appearance_streaming`, `ccitt_images`, `clipping`, `colorspaces` (CMYK expectation rewritten), `image_decode`, `indexed_images`, `invalid_font_metrics`, `pdf_editor_render`, `shadings`, `transparency`, `type3_fonts`), page selection +38 | **yes, render** (454 render refs) and small parse/bitmap/instruction changes | `583f176a`; +20 PDFs, +38 pages; parse 1, render pages 454, instructions 9, bitmaps 7 (`has_soft_mask` false → true and new encoded hashes), bitmap data 1 | no |
| **#494** fix | `ecdda46` | In right-to-left text, a number (Persian or Arabic-Indic digits, with one separator between digits) is no longer reversed with the letters (`۱۴۰۱` was read `۱۰۴۱`). | `cells.h` `finish_text()`, `string.h` | `test_unit_rtl_digits.py` (new) | **yes, text** | `68d92195`; 11 parse refs + 22 textline files | no |
| **#505** fix | `a462eeb` | A `/ToUnicode` that is not a stream (string, dictionary, array) no longer throws; the font decodes as if it had none. Crash fix. | `page_font.h` `init_cmap()` | `test_unit_tounicode_fallback.py` (+3 cases) | only for such files (none in the dataset) | none | no |
| **#506** chore | `9b748f9` | Maintainer scripts to check out and push contributor PRs, `docs/maintainers.md`; docling-core ≥ 2.109; pypdf 6.21.1 → 6.21.4 (dev) with the compat test ignoring pypdf's new `xref_stream_maximum_entries` keyword; lock refresh. | `scripts/tools/checkout_pr.sh`, `push_pr.sh`, `pyproject.toml`, `uv.lock`, `docs/editing.md` | `test_unit_pdf_compat.py` | no | — | no |
| **#502** fix | `b3044fa` | An `/ActualText` span that contains a combining mark (kasra, ezafe hamza) is merged into one cell instead of being spread glyph by glyph, so the letter is no longer cut out of its word. | `stream.h` `apply_actual_text()` | `test_unit_actualtext_marks.py` (new) | **yes, text** (new page only) | `bbbea572`; + `fawiki-iran-p1.pdf` | no |
| **#507** fix | `9b1683f` | Dropping off-page cells and images in one pass instead of erasing one by one (quadratic → linear; 78.7 s → 0.09 s on a synthetic page). Same output. | `page_item_sanitators/page_dimension.h`, `page_images.h` | `test_unit_off_page_content.py` (new) | no (speed only) | none | no |
| **#499** fix | `89f3c4b` | A show that paints again the tail of the previous show and then continues is read once (LaTeX cross-reference numbers came out as `32` and `32)`). Regression from upstream #490 (in 7.28.0). | `cells.h` `remove_embedded_overprints()` | `test_unit_overprinted_text.py` (+cases), page selection +13 | **yes, text** (on 13 corpus pages outside the old selection) | `77e53057`; +13 pages of `PDF32000_2008.pdf` and `11586287754644715199-16.pdf` | no |
| **#501** feat | `074afd4` | Each glyph gets a **visibility**: painted, invisible (Tr 3), clip-only (Tr 7, unless a later paint shows through it), clipped-out (outside the clip), transparent (alpha 0), occluded (covered entirely by a later opaque rectangle fill or unmasked image). Words and lines no longer join glyphs of different classes. The text rendering mode starts at 0 (the PDF default) instead of −1. `intersects_with` (CHARS) skips every non-painted glyph instead of Tr 3/7 only. New option `do_detect_occluded_text` (default true; needs `keep_shapes` or `keep_clips`). Python: `cell.visibility`, passed to docling-core's `PdfTextCell.visibility` when docling-core has the field (2.110.0 has not); editor `get_invisible_text_cells(page_no, unit)`. | `text_visibility_tracker.h` (new, 374), `cells.h` (+453/−~80), `stream.h` (+217), `shape.h`, `text.h`, `page_xobject_image.h`, `page_cell.h`, `enums.h`, `config.h`, `page.h`, editor (`edit/exported_text_cell.h` new, `engine/docling_editor.h`, `edit.h`), pybind + Python | `test_unit_text_visibility.py`, `test_unit_invisible_text_cells.py`, `test_unit_pdf_editor_invisible_text.py` (new); regression tests stream results (memory); page selection +2; CI runs `-n 2` with a memory sampler | **yes**: `rendering_mode` on 906 references; two lines split (`10749817875312063576_009.pdf` p6 `UNESCO - EOLSS` → `UNESCO` + `- EOLSS`; `redp5110_sampled.pdf` p5 `Chapter 1. Securing …` → two lines) | `8e5b7836`; +2 PDFs (`TSX_TSB_2004.pdf` p21, `page_98.pdf` p1); 906 parse refs, 2 textline | **yes** |
| **#510** fix | `63a79a3` | `/Rotate`, `/CropBox` and `/Resources` inherited from the page tree are read (a one-page file whose `/Pages` sets `/Rotate 90 /CropBox …` came out portrait 612×792 instead of landscape 720×540). | `page_items/page_dimension.h`, `page.h` `decode_resources()` | `test_unit_inherited_page_attributes.py` (new, 451 lines) | **yes, geometry** for such files | (its PDF lands in `425b707b`) `inherited-rotate-cropbox.pdf` | no |
| **#503** fix | `0bd5dcb` | Right-to-left lines that Word paints as several runs out of order are joined and put in visual order (`می کند`, `پیاده` + `سازی شد`). Also the neutral-next-to-digit order in `finish_text()` (Hebrew `:1` → `1:`). | `cells.h` `collect_line_runs()` (+1,131), `string.h` (+140) | `test_unit_rtl_line_runs.py` (new), `test_regression_cell_contraction.py` (+136) | **yes, text** (32 RTL pages listed in the PR, plus `14327672304519301096-2.pdf` 5 pages and others) | `425b707b`; 40 parse refs, 79 textline | no |
| **#512** fix | `466f034` | A `/ToUnicode` CMap with an unclosed `<<` in its header is decoded again from its first mapping section, so its mappings are kept (Japanese text came out as U+FFFD). | `page_font.h` `decode_cmap_sections()` (new) | `test_unit_tounicode_fallback.py` (+cases) | **yes, text** (`16134591854657313890-2.pdf` p1, p2: all 172 words) | `e1b1ca79`; 2 parse refs, 2 instructions, 6 textline | no |
| 7.29.0 chore | `8e01591` | Version 7.29.0, CHANGELOG, lock. | `pyproject.toml`, `CHANGELOG.md`, `uv.lock` | — | no | — | no |
| **#514** chore | `843d4ee` | `filelock` 4.2.4 → 4.3.3 in `uv.lock` (closes three Dependabot alerts). docling-pdf's lock has the same 4.2.4 (`uv.lock:836`). | `uv.lock` | — | no | — | no |
| **#516** fix | `a7fab1c` | The zero-width non-joiner (U+200C) is kept inside Persian words (`می‌کند`), attached to the letter before it when a font paints it as its own glyph, and dropped where it joins nothing. | `pdf_sanitators/constants.h` (stop removing U+200C), `cells.h` `attach_zero_width_non_joiners()`, `trim_zero_width_non_joiners()` | `test_unit_zero_width_non_joiner.py` (new) | **yes, text** (3 pages) | `1873f15f`; 3 parse refs, 7 textline | no |

PyPI has 7.29.0 (= everything up to `8e01591`, without #514 and #516). The regression references each fix brought
are listed per page in the PR descriptions (#494, #499, #503, #512, #516); §3 has the counted file lists.

## 2. Mapping onto docling-pdf

### 2.1 Where the 7.28.0 code lives now, and whether docling-pdf has the fix

docling-pdf kept the parser's text pipeline file for file: `cells.h` differs from 7.28.0 only by the deleted
`sanitize_bbox()` (43 lines); `string.h`, `pdf_sanitators/constants.h`, `text.h`, `page_cell.h`, `enums.h`,
`page_item_sanitators/page_dimension.h` are byte-identical to 7.28.0. No fix is present already.

| PR | docling-pdf place (HEAD) | Already fixed? | Port effort | Conflicts / docling-pdf rules that apply |
|---|---|---|---|---|
| #494 | `cells.h:1448` `finish_text()`, `string.h:340` `is_rtl_char()` | no | apply | none |
| #499 | `cells.h:626`, `:1689`, `:1880` `remove_embedded_overprints()` | no | apply | test file merge only |
| #502 | `stream.h:253`, `:2577-2628` `apply_actual_text()` | no | apply | none (docling-pdf's form-depth guard at the top of `stream.h` does not touch it) |
| #503 | `cells.h:453`, `:976` `continues_line()`, `:468`, `:1021` `collect_line_runs()`, `string.h` | no | apply (after #501, which edits the same functions) | `test_regression_cell_contraction.py` exists in docling-pdf (ported); its +136 lines go onto docling-pdf's API |
| #505 | `page_font.h:2767-2790` (the `isString()` and "unknown" throws are still there) | no | apply | none |
| #507 | `page_item_sanitators/page_dimension.h:137-181`, `:310-332`; `page_images.h` (docling-pdf removed the empty destructor; the new two-iterator `erase` adds cleanly) | no | apply | none |
| #510 | `page_items/page_dimension.h:328` (`/Rotate`), `:393-400` (`/CropBox`); `page.h:503-517` (`/Resources` from the direct parent only) | **no for the parser.** The editor already reads inherited `/Rotate` and `/CropBox` (`edit/page_ops.h:223`, `:231`, `getAttribute`), and `page.h:468` resolves inherited `/Resources` when `resolve_inherited_resources` is set (editor path only; the parser passes the default `false`). So today parser and editor disagree on such pages; the port makes them agree. | apply | none |
| #512 | `page_font.h:2762-2765` | no | apply, plus two adaptations: `to_shared_ptr(...)` does not exist (docling-pdf removed `qpdf_compat.h`; `getStreamData()` already returns a `shared_ptr`) | — |
| #516 | `pdf_sanitators/constants.h:53` (`{"\u200C", ""}`), `cells.h` `sanitize_text()` | no | apply | one context conflict with the deleted `sanitize_bbox()` declaration (trivial) |
| #493 | `blend2d_renderer.h` (5,390 lines, docling-pdf +65/−40 since 7.28.0: auto-merges), `render_instructions.h:906`/`:943` (the shifted-copy line: docling-pdf's `copy.redecode_` (Q106, L258) and upstream's `copy.matte_color` both stay), `page_shading.h:254` (upstream moved the `/BBox` block; docling-pdf made it locale-safe: keep the locale-safe call in the moved block), `page_xobject_image.h:16` (includes; drop `qpdf_compat.h`), `page.h:1362-1420` (annotation appearance) | no | **the largest part**; manual in `page.h`, mechanical elsewhere | (1) three new `getNumericValue()` calls and one `to_shared_ptr` must become `utils::numeric::locale_safe_numeric_value` / plain `getStreamData()`; the pre-commit hook `locale-safe-numbers` catches the first. (2) **Interplay with docling-pdf's re-decoder** (L236, L258: `bitmap_instruction::redecoded_for`, `render_instructions.h:950-969`, set in `bitmap.h:626`): #493 changes what an image decode produces (CMYK JPEG with `/Decode`, JPEG/JPX soft masks, `/Matte`); the re-decode path must produce the same at every scale, or lazy and eager renders differ again (L236's rule). Needs its own route rows. (3) The Blend2D and asmjit pins are the same in both trees. |
| #501 | `text.h:137` (`rendering_mode = -1`), `page_storage.h:347` (`intersects_with` skips Tr 3/7 — docling-pdf moved it from `page.h` to page storage), `page.h:685` (end of the content decode, where `apply_text_visibility()` goes), `stream.h`, `shape.h`, `config.h` (docling-pdf's `decode_config` lost 40 lines; the new field is added there), C API cell fields `src/capi/docling_pdf.cpp:715-735`, request flags `:1582-1599` | no | core: mechanical except `page.h`; API: new (§2.2) | the editor half conflicts in `engine/docling_editor.h` (2 regions, 79 lines) and `edit.h` (docling-pdf dropped `edit/exported_image.h`) |
| Tests | 11 new upstream unit files are absent in docling-pdf; 13 changed files exist in ported form (docling-pdf's tests use `docling_pdf` and `tests/pdf_builder.py`, not `docling_parse`) | — | every new or changed case is rewritten on docling-pdf's public API (as 5b did) | `test_regression_threaded_parse.py` is gone in docling-pdf; its #493/#501 changes (streaming verification, memory) do not apply |

The probe (scratch clone, `git cherry-pick -n` of every code commit in upstream order onto HEAD) showed: #494,
#502, #507, #510, #512, #505, #499 apply to HEAD without a code conflict even without #493 and #501 (only test files
and `tests/constants.py` conflict). #503 and #516 apply cleanly only after #501 (shared `cells.h` functions). #501
depends on #493's `shape.h`/`text.h`/`stream.h`/`page_xobject_image.h` lines. This fixes the commit order (§5).
Not verified: that the merged tree builds (no build was run).

### 2.2 New API from #501, in all four languages (U1)

docling-pdf's cells are columnar tables (`dpdf_table_column`, spec §8); the ABI is unfrozen (version 0), so new
columns and functions are additive. What it would take:

| Item | C ABI | C++ SDK | Python | Rust |
|---|---|---|---|---|
| Per-cell visibility (CHAR, WORD, LINE tables) | a `visibility` column in `cell_fields` (`docling_pdf.cpp:715`), dtype per Q120: I32 with an output value set `DPDF_TEXT_VISIBILITY_PAINTED 0 … OCCLUDED 5` (spec §1.6: output value sets may grow) | `DOCLING_PDF_FIELD(Column<std::int32_t>, visibility)` in `CellTable` (`docling_pdf.hpp:452-481`) and an `enum class TextVisibility` | table column (`memoryview`) and `Cell.visibility` (an `IntEnum`), `_native.pyi:416`, `:502`, `src/python/native.cpp` | column in `rust/docling-pdf/src/page.rs:690`, a `#[non_exhaustive] enum TextVisibility` |
| Occlusion switch (`do_detect_occluded_text`, default true) | `dpdf_request_set_detect_occluded_text(request, bool, err)` (one `DPDF_REQUEST_FLAG` line; docling-pdf drops the `do_` prefix, as for `char_normalization`) | `PageRequest::detect_occluded_text(bool)` | `PageRequest(..., detect_occluded_text=True)` | builder method |
| `intersects` (CHARS) | behaviour: skips every non-painted cell (upstream) instead of Tr 3/7 only | same | same | same |
| Editor's invisible-text list (`get_invisible_text_cells(page_no, unit)`) | per Q122 | | | |

Each needs a spec row (`docs/api/spec.md` §6.1 options, §8 cell table; the `rendering_mode` row at spec line 979
says "−1 when the content stream never set one", which #501 makes untrue, Q119), a conformance row
(`tests/conformance/slice.tsv`, `tests/cpp/test_sdk_conformance.cpp`, the Rust and Python runners), and the
four-language tests. Docling's use of `visibility` (docling-core's `PdfTextCell.visibility`) belongs to the Docling
integration (L192), not here.

## 3. The dataset rebuild

### 3.1 What changed in the original dataset (`7f1cfbf1` → `1873f15f`)

Counted from the Hugging Face file lists of all nine revisions (`/tmp/upstream-port/hf/trees.json`, blob ids
compared):

| Revision | Pinned by | Added | Changed |
|---|---|---|---|
| `583f176a` | #493 | 20 PDFs (BO767), 38 pages: parse 38, textline 114, render pages 38, instructions 38, bitmaps 38, bitmap data 44 | parse 1, render pages **454**, instructions 9, bitmaps 7, bitmap data 1 |
| `68d92195` | #494 | — | parse 11, textline 22 |
| `bbbea572` | #502 | `fawiki-iran-p1.pdf` (1 page, all kinds) | — |
| `77e53057` | #499 | 13 pages of two existing PDFs (all kinds; 3 bitmap data) | — |
| `8e5b7836` | #501 | `TSX_TSB_2004.pdf` p21, `page_98.pdf` p1 (all kinds) | parse **906**, textline 2 |
| `425b707b` | #503 | `inherited-rotate-cropbox.pdf` (#510; parse, render page, instructions, bitmaps) | parse 40, textline 79 |
| `e1b1ca79` | #512 | — | parse 2, instructions 2, textline 6 |
| `1873f15f` | #516 | — | parse 3, textline 7 |
| **total** | | **24 PDFs, 55 pages**; parse 55, textline 165, render pages 55, instructions 55, bitmaps 55, bitmap data 49 | of the old files: parse **860/1,021**, textline 92/3,063, render pages **454/1,021**, instructions 11, bitmaps 7, bitmap data 1 |

Totals at `1873f15f`: 490 PDFs, 1,076 parse references, 3,228 textline files, 1,076 render pages / instructions /
bitmaps, 547 bitmap data files; 3.03 GB (2.72 GB before; 848 MB changed or new). The files no test reads (`README.md`,
`.gitattributes`, `cases/`, `errors/`, `forms/`, `tools/`, `visualizations/`; Q44) did not change.

Samples (downloaded, not more): six #501 files differ **only** in `rendering_mode` −1 → 0 (40 to 4,188 cells each);
#503 on `14327672304519301096-2.pdf` p1 changes the order of a colon and a digit (`:1` → `1:`); #493's
`font_11.pdf` p2 bitmaps gain `has_soft_mask: true` and new encoded hashes; twelve of the 454 changed render pages,
one in 38: eleven change by 1 or 2 levels on 3 to 2,968 pixels (≤ 0.15 %), `multi_page.pdf` p3 by up to 74 levels on
907 pixels.

### 3.2 How `scripts/tools/build_docling_pdf_dataset.py` rebuilds it

1. Bump `HF_DATASET_REVISION` in `tests/constants.py` to `1873f15f…` and port upstream's
   `tests/regression_page_selection.py` additions (+53 lines: 38 BO767 pages, 13 #499 pages, `fawiki-iran-p1`,
   `TSX_TSB_2004` p21, `page_98` p1). Tracked change.
2. Move the old `tests/data` (at `7f1cfbf1`) and `.references/docling-pdf-dataset/` aside, not delete: the delta
   collector and the before/after comparison need them, and the script refuses a non-empty target. Download
   `tests/data` at the new revision (the existing `data_utils` flow writes `.hf_revision` and the per-file download
   metadata the script checks).
3. Run the script unchanged. It converts **every** parse reference (L143 (1): 1,076), copies PDFs, render
   references and textline files byte for byte with a hash check (L143 (4): 7,090 → **7,493** copies), checks every
   source file against the revision metadata, and writes a fresh `manifest.json` (closes B53 for this build).

What still holds: the script reads no docling-core and needs no change; the format-2 record has no field for
anything new (the new references carry exactly the 12 cell keys of 7.28.0's: no `visibility`, no `clip_bbox`).
The L140 placeholder check passed on the 8 new-revision files sampled (`convert_page`, run read-only from
`/tmp/upstream-port/scripts/conv.py`): `rgba` default, `orig == text`, `index` = position, `parent_id` 0; it must
pass on all 1,076 (refused must be 0). `rendering_mode` is copied as is, so the −1 → 0 change reaches docling-pdf's
references unchanged (L139: not adjusted).

Reviewed exceptions: the only entry, `QPDF11_EXTRA_HYPERLINK` (`tests/groundtruth_page.py:578`, annotations
of `annots_01.pdf`/`annots_02.pdf` under system qpdf 11), is untouched by the new revision. The 24 new PDFs have not
been run with qpdf 11 (the RHEL job); any qpdf-11 difference there would be a new entry and goes to the owner
(L143 (2)). The delta report's "same data, new form" classes (link URIs through `normalize_uri`, reversed
annotation boxes) are comparator rules, not exceptions; new pages may add instances, which the collector would show.

Publication and the docling-pdf dataset pin stay release-prep items (L175, Q44, Q45); nothing here publishes.

## 4. Verification

**Regression tests are not enough for #493.** docling-pdf's render test has a tolerance (`rendering_regression.py:30`,
mean absolute error 3.0), and most of the 454 changed render references move by 1 or 2 levels, so the suite would
pass on most of them with or without the renderer port. Pixel equality with upstream (L258's rule, now against
upstream main) needs the exact comparison of the delta collector.

**The delta collector can be pointed at upstream main** (`docs/plans/review/delta-report-evidence/scripts/`, local
only): (1) `setup_v728pkg.sh` takes `v7.28.0:tests/<f>`; a ref argument (`upstream/main`) is enough: of its eight
helper files only three changed upstream (page selection, an `unload()` in `test_regression_parse.py`, an
`output_path` keyword in `rendering_regression.py`), all compatible. (2) `collect.py` imports `docling_parse` from
its venv: install upstream main built from source at `a7fab1c` into a second venv (PyPI's 7.29.0 lacks #516 only;
it would serve for everything but the three #516 pages). docling-core 2.110.0 satisfies the new ≥ 2.109.0.
(3) Its `tests/data` must be the `1873f15f` copy, so its stored-reference check then checks upstream main against
its own references. (4) For `visibility` the 7.28.0-style docling-core page has no field; the collector reads it from
upstream's raw decoder (`pdf_parsers` cell `.visibility`) and compares it with docling-pdf's new column. No full
collection was run.

Per output change, what to show the owner:

| Change | Test / proof | Pages |
|---|---|---|
| #494, #499, #502, #503, #512, #516 (text) | `test_regression_parse` on the new references; collector parse route vs upstream main = 0 differences; per page a before/after line list (docling-pdf HEAD, docling-pdf ported, upstream main, pypdfium2 text) | the 11 / 13 / 1 / 36 / 2 / 3 pages of §3.1 (lists in `/tmp/upstream-port/hf/`) |
| #501 `rendering_mode` | collector: equal to upstream main; one count table (cells −1 → 0 per page) | 906 reference pages; corpus-wide count |
| #501 visibility and line splits | collector: visibility column equal to upstream's raw value on every page; the two split lines shown | `10749817875312063576_009.pdf` p6, `redp5110_sampled.pdf` p5, `TSX_TSB_2004.pdf` p21, `page_98.pdf` p1 |
| #510 geometry | `test_unit_inherited_page_attributes` port; parser and editor geometry agree | `inherited-rotate-cropbox.pdf` p1 |
| #493 render | collector render route: docling-pdf == upstream main pixel for pixel (eager and lazy, L236); **picture page** (L227: 7.28.0 \| upstream main \| pypdfium2 \| docling-pdf, with the difference maps) per Q125 | the 38 BO767 pages, the 454 changed render pages, any page where docling-pdf ≠ upstream main |
| #493 bitmaps / instructions | collector bitmap and instruction routes = upstream main; image picture page for the 7 soft-mask pages | 7 bitmaps pages, 11 instruction pages |
| #505, #507 | unit tests only (no dataset page; #507 output identical by construction) | — |

Proportional (L40): unit files per commit, the regression and collector runs once per agent on the pages named above,
the full suite once at the end.

## 5. Commit split (serial, one writing agent at a time)

Order follows upstream's dependencies (§2.1). Each commit builds and passes its own unit tests; the regression suite
is run once per agent against the **new** references and its remaining differences must be exactly the pages of
the PRs not yet ported (Q124).

- **Agent 1 — references and independent text fixes.**
  1. `tests`: source pin `1873f15f`, upstream's page-selection additions; local rebuild of the dataset (§3.2; the old
     folders kept aside). Records the regression's starting difference list.
  2. #505 + #512 (`page_font.h`, `to_shared_ptr` adapted) with the `/ToUnicode` tests.
  3. #494 + #502 + #499 + #507 + #510 (`cells.h`, `string.h`, `stream.h`, both `page_dimension.h`, `page.h`
     resources) with their five unit files ported. (May split 3a text / 3b geometry if the agent prefers.)
- **Agent 2 — #493 render fixes.**
  1. Image decoding: CMYK JPEG `/Decode`, CCITT G3, JPEG/JPX soft masks, `/Matte` (`page_xobject_image.h`,
     `page_image.h`, `bitmap.h`, `ccitt_utils.h`), **and the same through the re-decoder** (route rows).
  2. Shading Type 7, clip outlines, annotation appearance paint order (`page.h`), transparency compositing, strip
     seams (`render_instructions.h`, `page_shading.h`, `shape.h`, `text.h`, `blend2d_renderer.h`); the 11 unit files.
  Then the collector's render, bitmap and instruction routes against upstream main; the picture page (Q125).
- **Agent 3 — #501 visibility.**
  1. Core: tracker, per-glyph visibility, class split, `rendering_mode` 0 (Q119), `intersects`, config field; unit
     tests on the C++/Python internals that need no new API.
  2. Public API in four languages (Q120, Q121), spec and conformance rows, the upstream visibility tests ported.
  3. Only if Q122 (b) or (c): the editor function.
- **Agent 4 — #503, #516, chores.**
  1. #503 (`cells.h`, `string.h`, `test_regression_cell_contraction.py` additions, `test_unit_rtl_line_runs`).
  2. #516 (`constants.h`, `cells.h`, `test_unit_zero_width_non_joiner`).
  3. Chores per Q123 (`uv lock --upgrade-package filelock`; pypdf 6.21.4 and its compat test, if chosen).
  Then the regression on the new references: 0 differences; the collector's parse route against upstream main.
- **Final gate:** full suite once, the conformance runners (C ABI/C++ ctest, Rust `cargo test`, Python), the
  pre-commit hooks; the output-change page for the owner (L139, L143); then the external review (Codex, read-only)
  with validation and fix-up as in earlier steps. Before the first commit, `git fetch upstream` to confirm no
  commit landed after `a7fab1c` (L191's lock).

## 6. Open decisions for the owner

**Q119 — `rendering_mode` −1 → 0 (#501).** Facts: upstream now starts the text rendering mode at 0, the PDF
default (ISO 32000-1, Table 104); 906 of the new parse references carry 0 where 7.28.0 had −1 for text that never
sets `Tr`; docling-pdf's spec (§8, line 979) documents −1 for that case. Options: (a) follow upstream: the column
reads 0, the spec row changes, the references are used as they are; (b) keep −1: docling-pdf would differ from
upstream on 906 pages and its references would have to be adjusted, which L139 forbids. **Recommendation: (a).**

**Q120 — Shape of `visibility` in the four languages.** Facts: upstream exposes a string (`"painted"`,
`"invisible"`, `"clip-only"`, `"clipped-out"`, `"transparent"`, `"occluded"`) from a C++ enum; docling-pdf's enum-like
cell data is I32 (`rendering_mode`) and its output value sets may grow within ABI 1 (spec §1.6). Options: (a) I32
column with `DPDF_TEXT_VISIBILITY_*`, C++ `enum class`, Python `IntEnum`, Rust `#[non_exhaustive]` enum;
(b) a UTF-8 text column with upstream's strings; (c) not exposed (behaviour only). **Recommendation: (a)**, names
as upstream's, with a to-string helper only if Docling's integration needs the strings.

**Q121 — The occlusion option and the `intersects` change.** Facts: `do_detect_occluded_text` defaults to true and
decides `occluded`; it costs a tracker over every later rectangle fill and image (not measured yet); `intersects`
with CHARS then skips occluded, clipped-out and transparent text, not only Tr 3/7. Options: (a) public request
switch `detect_occluded_text`, default true, as upstream, in all four languages; (b) always on, no switch;
(c) default false. **Recommendation: (a)**; Agent 3 measures the cost on the performance benchmark and reports it
before the commit, and the host asks again only if it is large.

**Q122 — The editor's invisible-text list.** Facts: upstream adds `PdfEditor.get_invisible_text_cells(page_no,
unit)` (Python, through new editor bindings); in docling-pdf, `editor.page(n)` already returns a parsed page with
the same cell tables, so with Q120 the list is a filter on `visibility != painted`. Options: (a) no new function, a
documented recipe; (b) a new editor function in all four languages; (c) a Python-only helper (breaks U1).
**Recommendation: (a).**

**Q123 — The chores.** Facts per §1. Options per item, with the recommendation: #514 filelock bump —
**port** (three Dependabot alerts; same lock entry in docling-pdf); #506 pypdf 6.21.1 → 6.21.4 (dev) with the compat
test's new exception — **port** (the compat reference should track pypdf's fixes); #506 maintainer scripts and
`docs/maintainers.md` — **skip** (docling-parse's contributor workflow, archived after this step); #491 and #493's
quality-benchmark tooling and docs (the BO20/BO767 pages replacing the 145 rendering examples) — **skip, to the
backlog** (they describe docling-parse's renderer; refreshing them for docling-pdf needs the full BO767 run);
the workflow changes (#493, #501: `-n 2`, memory sampler) — **skip** (CI never ran, Q16); 7.29.0 version and
CHANGELOG — **skip** (docling-pdf's version is Q15; the release notes list the ported PRs).

**Q124 — How the references move.** Facts: upstream's pins step through eight revisions; docling-pdf's port order
differs (§5: independent text fixes first, #493, #501, then #503/#516), so no intermediate revision matches an
intermediate docling-pdf state. Options: (a) one rebuild at `1873f15f` at the start; each agent's regression
differences must be exactly the pages of the PRs not yet ported, the last agent ends at 0; (b) one rebuild at the
end, with interim checks only against the collector; (c) a rebuild per upstream revision in upstream's order
(the port then follows upstream's order strictly; eight rebuilds of about 12 minutes each).
**Recommendation: (a).**

**Q125 — The render picture page for #493 (needs a picture page first).** Facts: 454 of 1,021 render references
change; the twelve sampled change by 1 to 2 levels on ≤ 0.15 % of pixels, one by 74 levels; the PR's own examples
are on the 38 new BO767 pages. Options: (a) one picture page per page where docling-pdf ≠ upstream main after the
port (the expected case is none), plus the 38 BO767 pages and the 20 largest of the 454 by delta, and a counted
table of the rest; (b) a picture for all 454 + 38; (c) only a counted table. **Recommendation: (a)**, built by
Agent 2 before the owner is asked whether the render changes are accepted.

## 7. Facts found on the way (for the host)

- docling-pdf's parser and editor disagree today on pages that inherit `/Rotate` or `/CropBox` (editor reads them,
  parser does not); #510 removes the disagreement.
- #501's PR description says "0 change in char, word or line cells"; the merged PR's references change two lines
  and 906 `rendering_mode` fields (the description predates the merged scope).
- The new dataset adds 20 PDFs from the BO767 performance dataset and one CC BY-SA 4.0 Wikipedia page
  (`fawiki-iran-p1.pdf`); relevant to the publication questions (Q44) only.
- `tests/data` at `7f1cfbf1` is the delta report's stored-reference source; keep a copy before re-downloading.

Not done: no build of the merged tree, no full collection, no qpdf-11 run on the new PDFs, no measurement of the
occlusion tracker's cost.
