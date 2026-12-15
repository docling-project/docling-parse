# Upstream port: implementation report (L268–L270)

The core lane of the **Upstream port** step (`review/upstream-port-scoping.md` §5), one section per agent. The
chores lane writes its own report (`review/upstream-port-chores-report.md`).

## Agent 1 — references, #505, #512, #494, #502, #499, #507, #510

`git fetch upstream` before the first commit: `upstream/main` still at `a7fab1c` (L191's lock holds). macOS arm64,
fresh Release build `/tmp/upstream-port/agent1/build`; scratch, logs and scripts under `/tmp/upstream-port/agent1/`.

### Commits

- `e66440f` test(references): pin the docling-parse dataset at 1873f15f, port the page selection
- `f8d38d1` fix(fonts): a /ToUnicode that is not a stream, or with an unclosed `<<`, keeps the page (#505, #512)
- the commit with this section: fix(text, geometry): #494, #502, #499, #507, #510

### What each ports

| Commit | Upstream | Code | Tests |
|---|---|---|---|
| 1 | pin `1873f15f` (Q124), page selection of #493 (38 BO767 pages, `boe-a-2022-7191-p1`, a one-page document already in the dataset), #502 (`fawiki-iran-p1`), #499 (13 pages), #501 (`TSX_TSB_2004` p21, `page_98` p1) | — | — |
| 2 | #505 (a non-stream `/ToUnicode` is ignored), #512 (an unclosed `<<` in the CMap header: decode again from the first mapping section) | `page_font.h`; `to_shared_ptr(qpdf_obj.getStreamData())` → `qpdf_obj.getStreamData()` (docling-pdf has no `to_shared_ptr`; the call already returns a `shared_ptr`) | `test_unit_tounicode_fallback.py` +3 functions, 6 cases |
| 3 | #494 (RTL digits), #502 (`/ActualText` combining marks), #499 (repainted tail of the previous show), #507 (off-page cells and images dropped in one pass), #510 (inherited `/Rotate`, `/CropBox`, `/Resources`) | `cells.h`, `string.h`, `stream.h`, `page_item_sanitators/page_dimension.h`, `page_items/page_images.h`, `page_items/page_dimension.h`, `page.h` (`decode_resources`): upstream's hunks, applied without conflict and unchanged | new `test_unit_rtl_digits.py`, `test_unit_actualtext_marks.py`, `test_unit_off_page_content.py`, `test_unit_inherited_page_attributes.py`; `test_unit_overprinted_text.py` +5 functions, 11 cases |

The new code reads no number from a PDF object except `getIntValue()` on `/Rotate`, which upstream's hunk already
had and the `locale-safe-numbers` hook accepts (it passed on every commit).

**Test ports** use `docling_pdf` and `tests/pdf_builder.py`: cells through `page.cells(dp.CellKind.…)` and
`cell_box`, page size through `Page.geometry`, images through `visible_image_boxes`, the editor through
`docling_pdf.PdfEditor` and `tests/editor_reads.py` (render, layout text), the outline through
`Parser.document_info(...).outline()` (`page_width`, `page_height` for docling-core's `page_size`), the structure
box through `structure_tree` / `structure_elements`. Every upstream case is kept, with its expected values unchanged.

### Tests run

| Check | Result |
|---|---|
| build (Python module, C API, threaded tests), commits 2 and 3 | ok, no warning from `src/parse` |
| `test_unit_tounicode_fallback.py` | 13 passed; on HEAD's build 5 fail (the 3 non-stream and the 2 unclosed-header cases; the bad-section case passes before and after, as upstream) |
| the five commit-3 test files | 124 passed (5 + 3 + 3 + 39 + 74); on HEAD's build 36 fail (4 RTL digits, 2 marks, 1 off-page timing, 23 inherited attributes, 6 overprint); the editor rows of the inherited-attribute file pass on HEAD too (the editor already read inherited values, scoping §2.1) |
| neighbours (`test_unit_rtl_logical_order`, `_actual_text`, `test_regression_cell_contraction`, `_page_geometry_boxes`, `_rotated_cell_contraction`, `_resource_lookup`, `_shared_resource_images`) | 41 passed, 1 skipped, 1 failed on the package copy: `test_assets_beside_the_native_module` (it fails the same on HEAD's package copy, and passes in-tree: an environment artifact of the copy) |
| in-tree after swapping the commit-3 binaries in: the six files above + `test_unit_resource_lookup` | 139 passed |
| the #494 and #502 pages against those PRs' own reference revisions (`68d92195`, `bbbea572`; the 25 text-line files, downloaded to `/tmp/upstream-port/agent1/dl/`) | all 25 equal; on HEAD's build all 25 differ |
| `pre-commit run --files` per commit | clean (ruff reformatted the ported tests once; rerun clean before each commit) |
| `test_regression_parse.py`, `test_regression_threaded_render.py` on the new references, start and end | fail, as expected: the lists below |

### The dataset rebuild (scoping §3.2)

- Moved aside, not deleted: `tests/data` (revision `7f1cfbf1`) to `.references/tests-data.7f1cfbf1/`, the old
  local dataset to `.references/docling-pdf-dataset.7f1cfbf1/` (both git-ignored by `.references/*`, on the same
  disk, so they survive a reboot).
- `tests/data` downloaded at `1873f15f` with the `data_utils` flow (`.hf_revision`, per-file metadata).
- `DOCLING_PDF_GT_FORMAT=gz uv run --no-sync python scripts/tools/build_docling_pdf_dataset.py`, unchanged:
  **1,076 converted, 0 refused, 0 not at the revision, 7,493 copied**, 2.35 GB. The manifest records the build as
  `dirty` (the pin was still uncommitted then; committed unchanged as `e66440f`).
- A manifest check found one file of the **old** local dataset that differs from its own manifest:
  `fillable_form.pdf` p1, the L213 (3) refresh carried in by hand after that build. The new build has no such file
  (8,569 of 8,569 match). See finding 1.

### How the regression differences were listed

The two regression tests stop at the first failing field of each cell kind (parse) and at the first failing check
of each page and the first failing page (render), so a `rendering_mode` difference (#501) hides everything after it.
So each page was checked once more by a local driver (`/tmp/upstream-port/agent1/scripts/diffs.py`), with the
tests' own functions: parse route (`verify_page`, text-line counts, exact text-line exports), render route (parse
record, `compare_render_instructions`, `compare_bitmap_artifacts`, the image measurement with its tolerance, and
whether the image is pixel-equal). For analysis only, it also compares with the prediction's `rendering_mode` −1
read as 0 (what #501 changes), to see what else differs on a page; nothing in the references was changed. Each
differing file was then attributed to the upstream revisions that changed or added it (from the Hugging Face file
lists of all nine revisions, `/tmp/upstream-port/hf/trees.json`). Lists: `/tmp/upstream-port/agent1/start-pages.json`
and `end-pages.json`.

"Start" ran on HEAD's code (`ac9cfec`; the third fix-up build, the same code as `1e5e6a3`); "end" on the commit-3
build.

### Starting difference list (HEAD, new references)

971 pages differ. Every one is a page whose reference an upstream PR changed or added; per PR (a page counts under
each PR that changed one of its differing files):

| PR | Pages | What differs |
|---|---|---|
| #493 | 448 changed render pages, 4 bitmaps, 3 instructions, 1 parse | images within the tolerance (1–2 levels), `13570074629782512488-1.pdf` p2 shapes 9 vs 7 |
| #493 new (38 BO767 pages) | 38 | 28 images beyond the tolerance, 9 within, 21 bitmaps, 3 instructions; parse: `rendering_mode` (#501) and two more (below) |
| #494 | 11 | text (digit order) |
| #499 new | 13 | text |
| #501 | 906 + 2 new | `rendering_mode` −1 → 0 on all 906; the two line splits (`10749817875312063576_009.pdf` p6, `redp5110_sampled.pdf` p5) |
| #502 new | 1 (`fawiki-iran-p1.pdf`) | text |
| #503 | 40 | text |
| #510 (`inherited-rotate-cropbox.pdf`, added at #503's pin) | 1 | page size, cells, instructions, image |
| #512 | 2 (`16134591854657313890-2.pdf` p1, p2) | text |
| #516 | 3 | text |
| not explained by a PR | 2 | findings 1 and 2 |

Six of #493's 454 changed render references are pixel-equal to the old ones (only the PNG file changed) and to
docling-pdf: `11033738705194660817-2.pdf` p5, `2206.01062.pdf` p1, p5, p9, `2508.13113v2.pdf` p2,
`ligatures_01.pdf` p1. Of #493's 9 changed instruction files and 7 changed bitmap files, 3 and 4 differ from
docling-pdf (not looked into: agent 2's collector covers them).

### Remaining difference list (after commit 3)

970 pages differ (one page fewer: `a5a2e4e8-bf96-43c5-a518-324b99a05d68-186.pdf` p1, a #494 page, now matches in
full). Every remaining difference belongs to a PR not ported yet (#493, #501, #503, #516), except findings 1 and 2.

**The pages of the ported PRs now equal their references exactly, but for #501's `rendering_mode`:**

- #494, 11 pages: `a5a2e4e8-…-186.pdf` p1 equal in full; `11502661831409318491_002.pdf` p5 only `rendering_mode`;
  the other 9 are also #503 pages (their remaining text difference is #503's); all 22 text-line files equal #494's
  own revision `68d92195`.
- #499, 13 pages (`11586287754644715199-16.pdf` p2; `PDF32000_2008.pdf` p102, 157, 194, 260, 312, 313, 314, 330,
  336, 339, 340, 533): only `rendering_mode`; text lines exact.
- #502, `fawiki-iran-p1.pdf` p1: its text-line files equal #502's own revision `bbbea572`; against `1873f15f` it
  differs by the zero-width non-joiner (#516) and #503's line order.
- #510, `inherited-rotate-cropbox.pdf` p1: only `rendering_mode`; instructions and bitmaps equal; the image is
  pixel-equal (0 changed pixels; it was 1224×1584 instead of 1440×1080 before).
- #512, `16134591854657313890-2.pdf` p1, p2: only `rendering_mode`; instructions and text lines equal.
- #505, #507: no dataset page (unit tests only).

**Remaining, per not-yet-ported PR:**

| PR | Pages | Lists |
|---|---|---|
| #493 | 448 changed render pages within the tolerance (the 454 changed render references less the six PNG-only changes); bitmaps 4: `11315887125936234472_013.pdf` p3, `5ad16b0d-0f4d-4e15-8aa3-139e7d3f785e-9.pdf` p1, `complex_invisible_fonts_02.pdf` p1, `font_11.pdf` p2; instructions 3: `13570074629782512488-1.pdf` p2, `c9612bab-d235-4788-8194-6cc78b4d7456-1.pdf` p1, `f7708bdc-df67-4ad4-8bbc-4efddb1f788c-1.pdf` p1; parse 1: `13570074629782512488-1.pdf` p2 (shapes) | the 448: every page of `/tmp/upstream-port/hf/render_changed.txt` but the six |
| #493 new | 38: images beyond the tolerance 28 (`1064120.pdf` 1, 28, 34; `1096078.pdf` 1, 2; `1167316.pdf` 51; `1170211.pdf` 4, 15; `1275901.pdf` 42; `1408320.pdf` 87, 105; `1468459.pdf` 1, 15, 18; `1662984.pdf` 27; `1678786.pdf` 21; `1687911.pdf` 8, 23, 43; `2102641.pdf` 10, 23; `2212867.pdf` 1; `2232872.pdf` 1; `2312271.pdf` 25, 41, 72, 96, 98), within 9 (`1067785.pdf` 28; `1293644.pdf` 387; `1408320.pdf` 91; `1460829.pdf` 1; `1680225.pdf` 1; `2033290.pdf` 34; `2102641.pdf` 13; `2182429.pdf` 1; `2312271.pdf` 74); bitmaps 21, instructions 3 (`1167316.pdf` 51, `1687911.pdf` 43, `2102641.pdf` 23); parse beyond `rendering_mode`: `1167316.pdf` p51 (below), `1680225.pdf` p1 (finding 2) | |
| #501 | 906 changed references (`rendering_mode` on every one) + `TSX_TSB_2004.pdf` p21, `page_98.pdf` p1; line splits on `10749817875312063576_009.pdf` p6 (58 vs 57 lines) and `redp5110_sampled.pdf` p5 (24 vs 23) | the 906: every parse reference #501's pin `8e5b7836` changed |
| #503 | 40: `069af5ebf89bc7b3_0030.pdf` 1; `11816493302388412838-4.pdf` 7; `14327672304519301096-2.pdf` 1, 2, 3, 5, 6; `153a16136ed8f5ac_0011.pdf` 1; `17791c05056ff856_0022.pdf` 1; `270fc4c23ca056b4_0025.pdf` 1; `335fea0ba454ba15_0004.pdf` 1; `4160141760688927471-1.pdf` 1; `4796728975040539044-1.pdf` 1; `490193be45e28959_0004.pdf` 1; `60d7bccfcfdf7ae6_0004.pdf` 1; `65e32285b042b013_0027.pdf` 1; `6789603da459eee1_0017.pdf` 1; `9528c2089295e005_0001.pdf` 1; `994ed640a9c152e5_0001.pdf` 1; `99b7c55253747f9b_0002.pdf` 1; `b3f8917b0485daed_0007.pdf` 1; `b6855cce7fbfd31b_0004.pdf` 1; `b766d7d18edf92b1_0002.pdf` 1; `b9a8492e20c62472_0001.pdf` 1; `baf6f228d11953b9_0052.pdf` 1; `bc28af92f730f7a4_0001.pdf` 1; `d01effade60c7832_0001.pdf` 1; `d1772bd40a118271_0001.pdf` 1; `da04f7ddb6f59004_0025.pdf` 1; `dd2cc16445584ea7_0017.pdf` 1; `ddf7d91a5a010970_0020.pdf` 1; `ead2c552b489aac1_0004.pdf` 1; `ec62f8dc0265e965_0018.pdf` 1; `f41b4838d5d45f01_0004.pdf` 1; `fawiki-iran-p1.pdf` 1; `right_to_left.pdf` 1; `right_to_left_01.pdf` … `_04.pdf` 1 | word counts, the order of a colon or full stop next to a digit (`1:` vs `:1`), joined runs |
| #516 | 3: `4160141760688927471-1.pdf` p1, `60d7bccfcfdf7ae6_0004.pdf` p1, `fawiki-iran-p1.pdf` p1 | the zero-width non-joiner (`ی‌` vs `ی`) |

`1167316.pdf` p51 (a #493 page): docling-pdf reads seven more character cells (text `505152 53484833`, a Type 3
font) than the reference. docling-parse 7.28.0 reads them too (checked with 7.28.0 on that page), so #493's code removed them;
explained by #493, to be confirmed by agent 2.

### Findings for the owner (no agent accepts a difference, L139, L143)

1. **`fillable_form.pdf` p1, widget 58 (`Packing.0.8`): its box comes back reversed in the new reference.** The PDF
   stores the `/Rect` as `[449.441 77.0959 559.899 63.058]`; 7.28.0 passes it through; docling-pdf orders it (L211,
   owner). L213 (3): the owner had the one changed reference record refreshed in the local dataset, by hand, after
   its build. The raw reference at `1873f15f` holds the same unordered box as at `7f1cfbf1` (only #501's
   `rendering_mode` changed), and the build script converts it as stored, so the refresh is gone and the page
   differs again (`tables`: the box's `y0`/`y1`). Not an upstream change. Options: (a) carry the L213 (3) refresh
   into the new local dataset as before (one file, listed); (b) a comparator rule that compares the two `y` (and
   `x`) values of a widget and link box as an ordered pair, a shape-only rule like the delta report's; (c) leave it
   as a listed difference.
2. **`1680225.pdf` p1 (new with #493): two link boxes stored reversed** (`y0` 572.405, `y1` 559.04; 7.28.0 gives the
   same), which docling-pdf orders (L212, Q68). The same class as finding 1, new on a page the old dataset did not
   have; the same options. No other page differs in its widget or link boxes (every reference is a selected page; the only
   `tables` differences are these two pages and `13570074629782512488-1.pdf` p2, where #493's shapes difference
   stops the check before its widgets and links).

No other difference is unexplained.

### Backlog candidates (L42: not fixed)

1. **The pre-commit hooks run `uv run` without `--no-sync`** (`.pre-commit-config.yaml`: ruff, mypy). After the
   chores lane's `pyproject.toml` change, the first hook run synced the shared `.venv` and rebuilt the editable
   docling-pdf from the working tree, writing the in-tree binaries in `docling_pdf/` (here with commit 2's code, then
   uncommitted). Later runs used `UV_NO_SYNC=1`. Pre-existing (tooling).
2. **The render regression test reports only its first failure**, and per page stops at the first failing check
   (instructions, then bitmaps, then image); the parse test stops at the first failing field per cell kind. A
   later difference on the same page stays unseen until the first is fixed. Pre-existing.
3. **An owner-approved reference refresh lives only in the built folder** (finding 1): a rebuild from the script
   loses it, and nothing records it except the manifest hash mismatch. Pre-existing (the L213 process).
4. `test_unit_resource_lookup.py::test_assets_beside_the_native_module` fails on a package copy outside the repo
   (it passes in-tree). Pre-existing, test environment.

### How to rebuild (a reboot wipes `/tmp`)

- Build: `cmake <repo> -DCMAKE_BUILD_TYPE=Release -DDOCLING_PDF_BUILD_C_API=ON -DDOCLING_PDF_BUILD_THREADED_TESTS=ON
  -DDOCLING_PDF_BUILD_PYTHON=ON -DPython_EXECUTABLE=<repo>/.venv/bin/python
  -Dnanobind_DIR=<repo>/.venv/lib/python3.15/site-packages/nanobind/cmake` in `/tmp/upstream-port/agent1/build`,
  then `make -j10` (about 10 minutes fresh).
- Package copy: `/tmp/upstream-port/agent1/pkg.sh <repo>`; run pytest from the repo with
  `PYTHONPATH=/tmp/upstream-port/agent1/pkg --import-mode=append` and `DOCLING_PDF_RESOURCES=<repo>/docling_pdf/pdf_resources`.
- In-tree binaries: `/tmp/upstream-port/agent1/swap-in.sh <repo>` (done: the in-tree `docling_pdf/` holds the
  commit-3 build).
- The dataset needs no rebuild: `tests/data` (`1873f15f`) and `.references/docling-pdf-dataset/` stay; the old ones
  stay beside them under `.references/` (`tests-data.7f1cfbf1`, `docling-pdf-dataset.7f1cfbf1`).

### Hand-over for agent 2 (#493)

- **Start state:** the in-tree binaries and `/tmp/upstream-port/agent1/build` are the commit-3 code. The remaining
  #493 differences are the table above: 448 + 38 pages; for text, `1167316.pdf` p51 (seven Type 3 character cells
  that 7.28.0 also reads) and `13570074629782512488-1.pdf` p2 (shapes 9 vs 7) must match after the port.
- **Re-run the per-page list** with the driver on your package copy:
  `PYTHONPATH=<pkg>:. .venv/bin/python /tmp/upstream-port/agent1/scripts/diffs.py <out.jsonl> [doc.pdf …]`, then
  `python3 /tmp/upstream-port/agent1/scripts/attribute_rows.py <out.jsonl> <pages.json>` and `per_pr.py <pages.json>`.
  After #493 the expected remainder is #501's 908 pages, #503's 40, #516's 3, findings 1 and 2; the render
  tolerance hides 1-to-2-level misses, so the image rows' `mae`/`changed_pixels` must be 0 on the #493 pages
  (the driver records them; pixel equality with upstream main is the collector's, scoping §4).
- **`page.h`:** commit 3 changed `decode_resources()` only (inherited `/Resources`, #510); #493's annotation
  appearance block is elsewhere in the file. `stream.h` (#502's `apply_actual_text`) and `page_font.h` (#505,
  #512) are also already changed; #493's hunks in them did not overlap in the probe (scoping §2.1).
- **Keep:** `page_xobject_image.h`'s include of `qpdf_compat.h` stays dropped, `to_shared_ptr` becomes plain
  `getStreamData()`, and the three new `getNumericValue()` calls become `utils::numeric::locale_safe_numeric_value`
  (scoping §2.1).
- **Pre-commit:** run it with `UV_NO_SYNC=1` (backlog 1), or the hook rebuilds the in-tree binaries from your
  working tree.

## Agent 2 — Q126 (dataset box order), #493

macOS arm64, fresh Release build `/tmp/upstream-port/agent2/build` (same cmake line as agent 1's); scratch, logs and
scripts under `/tmp/upstream-port/agent2/`. Started at `4dd2e49` with agent 1's in-tree binaries.

### Commits

- `5c01865` test(references): the dataset build orders reversed widget and link boxes (L272 Q126)
- `485b2eb` fix(images): port upstream #493's image decoding: CMYK JPEG /Decode, CCITT Group 3, codec soft masks, /Matte
- the commit with this section: fix(render): port upstream #493's shadings, clips, annotation appearances,
  transparency and strip seams

### What each ports

| Commit | Upstream | Code | Tests |
|---|---|---|---|
| 1 | — (Q126, L272) | `tests/groundtruth_page.py` `order_annotation_boxes()` (orders each widget and link box of a converted record, returns one entry per changed box); `scripts/tools/build_docling_pdf_dataset.py` calls it after `convert_page` and lists every change under `ordered_annotation_boxes` in `manifest.json` (and its count under `counts`). `convert_page` stays pure. | `test_unit_groundtruth_page.py::test_order_annotation_boxes` |
| 2 | #493, image decoding | `page_xobject_image.h` (JPEG / JPEG 2000 / CCITT / JBIG2 soft masks through the image codec; `/Matte` read for DeviceGray and DeviceRGB images), `page_image.h` (`soft_mask_matte`), `bitmap.h` (matte handed to the instruction; CMYK JPEG: a declared CMYK space is process ink after the decoder applied `/Decode`), `ccitt_utils.h` (Group 3 rows with or without EOL), `render_instructions.h` (`matte_color`, kept beside `copy.redecode_` in the shifted copy), `blend2d_renderer.h` (matte removal before premultiplication) | upstream's new cases in `test_unit_ccitt_images.py` (+4), `test_unit_colorspaces.py` (+1), `test_unit_indexed_images.py` (+6); route rows in `test_regression_lazy_render.py` (below) |
| 3 | #493, the rest | `page_shading.h` (Type 7 tensor-product meshes; the moved `/BBox` block), `render_instructions.h` (clip outlines and rules, tensor mesh on the shading instruction), `shape.h`, `text.h` (text and Type 3 glyph clips kept as outlines), `stream.h`, `page_font.h`, `bitmap.h` (outline clips skipped for the image placement), `page.h` (non-widget appearances: own `/XObject`s, own paint order), `blend2d_renderer.h` (tensor mesh, compound and triangular clips, page as an isolated group, strip seams) | upstream's new cases in `test_unit_appearance_streaming.py` (+1), `test_unit_clipping.py` (+1), `test_unit_image_decode.py` (+1), `test_unit_invalid_font_metrics.py` (+2), `test_unit_pdf_editor_render.py` (+1), `test_unit_shadings.py` (+3), `test_unit_transparency.py` (+1), `test_unit_type3_fonts.py` (+1) |

**Merge.** Each file was merged three-way (`git merge-file`, base `6f7de18^`, theirs `6f7de18`, ours HEAD) in
`/tmp/upstream-port/agent2/merge/`; commit 2 took the image hunks of `bitmap.h`, `render_instructions.h` and
`blend2d_renderer.h`, commit 3 the rest. `page.h`, `stream.h`, `page_font.h` and `blend2d_renderer.h` merged without
a conflict (agent 1's `decode_resources()` change did not touch #493's appearance block). Three conflicts, resolved as
scoping §2.1 says: the shifted bitmap copy keeps both `copy.redecode_` and `copy.matte_color`; `page_shading.h`'s
`/BBox` block exists once, at upstream's new place, with the locale-safe read; `page_xobject_image.h` adds
`jpx_utils.h` without `qpdf_compat.h`. Adaptations: the four new `getNumericValue()` reads in `page_shading.h`
(`/BBox`, Type 7 `/Decode` twice) and the `/Matte` read use `utils::numeric::locale_safe_numeric_value`; `to_shared_ptr(stream.getStreamData(...))` is plain `getStreamData(...)`. A line-by-line
comparison of the change with upstream's (`git diff 6f7de18^ 6f7de18` against `git diff 4dd2e49`, per file) shows
no other difference. Skipped as briefed: `tests/rendering_regression.py` (in `6fe7a9f`), the benchmark docs and
scripts, the workflow, `tests/constants.py`, `tests/regression_page_selection.py` (in `e66440f`),
`tests/test_regression_threaded_parse.py` (gone in docling-pdf).

**Test ports.** docling-pdf's copies of these 11 files already use upstream's helper names (`render_page`,
`simple_page_pdf`, `stream_object`, `region_image`), so most cases apply unchanged. Changed: `_export_bitmap_artifacts()`
→ `render_export(result.page)[1]`; `page.textline_cells` → `page.cells(dp.CellKind.line_cells)`;
`bitmap_resources[0].rect` (parsed vs rendered page) → `visible_image_boxes(...)[0]`; `docling_parse.pdf_editor`
→ `docling_pdf.PdfEditor` with `editor_reads.rendered_page`. Expected values unchanged.

**Re-decoder (L236, L258).** docling-pdf's re-decoder calls the same `decode_samples()` as the first decode, so the
CMYK `/Decode` fix reaches it; soft-masked, CCITT and JBIG2 images never get a re-decoder (`decode_shift` is 0 for
them), and `redecoded_for` copies the instruction, `matte_color` included. The route matrix
(`test_regression_lazy_render.py`) now runs on five documents: `2206.01062.pdf` as before, and four synthetic pages:
an oversampled CMYK JPEG with `/Decode [1 0 1 0 1 0 1 0]` (256 px drawn at 60 pt, so it decodes reduced and later
renders re-decode), JPEG and JPEG 2000 soft masks with `/Matte`, a CCITT Group 3 image; each lazy, eager at scale 1
and 2, and in the canvas form, rendered at both scales (80 cases, 16 per document).

### Tests run

| Check | Result |
|---|---|
| build (Python module, C API, threaded tests), commits 2 and 3 | ok, no warning from `src/parse` or `src/render` |
| `test_unit_groundtruth_page.py` (commit 1) | 92 passed |
| commit 2: `test_unit_ccitt_images`, `_colorspaces`, `_indexed_images`, `test_regression_lazy_render` | 110 passed; on the pre-#493 binaries 9 fail (2 Group 3 without EOL, 1 CMYK with `/Decode`, 3 matte, 3 codec soft masks; the route rows pass there too: they test route equality) |
| commit 2 neighbours (every unit file naming SMask, CCITT, DeviceCMYK or JBIG2, `test_unit_image_decode`, `_bitmap_artifacts`) | 1452 passed, 26 skipped |
| commit 3: the eight test files | 113 passed; on the pre-#493 binaries 10 fail (the new cases but the signature-widget one, which upstream added as a guard and which passes before and after) |
| commit 3 neighbours (25 render, widget, appearance, pattern, shading, soft-mask, Type 3, editor and route files) | 1669 passed, 26 skipped |
| `pre-commit run --files` per commit (`UV_NO_SYNC=1`) | clean (ruff reformatted commit 1's test once; rerun clean before the commit) |

### The dataset rebuild with the ordered boxes (Q126)

`DOCLING_PDF_GT_FORMAT=gz uv run --no-sync python scripts/tools/build_docling_pdf_dataset.py --target
.references/docling-pdf-dataset.new`, after commit 1 (manifest `built_by` = `5c01865`, not dirty): **1,076 converted,
0 refused, 0 not at the revision, 7,493 copied, 3 boxes ordered**. The manifest's `ordered_annotation_boxes`:

| File | Page | Table, index | Before (`x0 y0 x1 y1`) | After |
|---|---|---|---|---|
| `fillable_form.pdf` | 1 | widgets 58 | 449.441 77.096 559.899 63.058 | 449.441 63.058 559.899 77.096 |
| `1680225.pdf` | 1 | hyperlinks 0 | 142.108 572.405 390.143 559.04 | 142.108 559.04 390.143 572.405 |
| `1680225.pdf` | 1 | hyperlinks 1 | 442.58 572.405 540.314 559.04 | 442.58 559.04 540.314 572.405 |

No other record changed: against agent 1's build, by the two manifests' hashes, only these two record files differ
(8,569 files each). The new build replaced `.references/docling-pdf-dataset/`; agent 1's build is kept beside it as
`.references/docling-pdf-dataset.1873f15f-unordered/` (can be deleted); the `7f1cfbf1` copies are untouched. With
it, both pages equal their references but for #501's `rendering_mode` (agent 1's findings 1 and 2 are closed);
`1680225.pdf` p1's image needed #493 too (8.7 mean before, pixel-equal after).

### Exact check (once, on the commit-3 build)

- **Page renders, eager at scale 2** (agent 1's per-page driver plus an exact comparison of every channel of every
  pixel with the reference PNG, no threshold; `/tmp/upstream-port/agent2/scripts/diffs2.py`): **1,076 of 1,076
  render pages identical**, among them all 454 changed and 38 new #493 pages. No page has a difference, so there
  is no max/mean/share to report.
- **Page renders, lazy** (fetched without an eager render, rendered later at scale 2; `exact_lazy.py`): the 492
  #493 pages, **492 identical**.
- **Instructions and bitmap records** (`exact_bi.py`: the normalized instruction export and the bitmap record
  compared with `==` to the reference JSON, stricter than the regression's comparators, see backlog 1): the 38 new
  pages and the 9 other pages with a #493-changed instruction, bitmap or bitmap-data file, **47 of 47 equal** in
  both.
- `1167316.pdf` p51 (the seven Type 3 character cells) and `13570074629782512488-1.pdf` p2 (shapes 9 vs 7) now equal
  their references but for `rendering_mode`.

### Remaining difference list (after commit 3)

The regression on the new references, run once: `test_regression_parse.py` fails with 2,777 page kinds (the first
being `rendering_mode`), `test_regression_threaded_render.py` stops at its first page on `rendering_mode`; the 11
other tests of the two files pass. The per-page driver (`end.jsonl`, `end-pages.json`): **911 pages differ, all in
parse fields; no instruction, bitmap or image difference anywhere.** Per PR (a page counts under every PR that
changed one of its differing files):

| PR | Pages | What differs |
|---|---|---|
| #501 | 906 + 2 new (`TSX_TSB_2004.pdf` p21, `page_98.pdf` p1) | `rendering_mode` −1 → 0; beyond it only the two line splits, `10749817875312063576_009.pdf` p6 (58 vs 57 lines), `redp5110_sampled.pdf` p5 (24 vs 23) |
| #503 | 40 (agent 1's list) | word and line counts, digit/punctuation order, joined runs |
| #516 | 3 (`4160141760688927471-1.pdf` p1, `60d7bccfcfdf7ae6_0004.pdf` p1, `fawiki-iran-p1.pdf` p1) | the zero-width non-joiner |

911 = the 908 #501 pages plus three whose reference #501's pin did not change: `f41b4838d5d45f01_0004.pdf` p1 and
`b6855cce7fbfd31b_0004.pdf` p1 (#503 text) and `inherited-rotate-cropbox.pdf` p1 (#510's file, added at #503's pin:
only `rendering_mode`, as in agent 1's list). The #493, #494, #499, #502, #510 and #512
pages differ only in `rendering_mode` (and the #503/#516 text where a page is also theirs). **Nothing else differs;
nothing is unexplained.**

### Backlog candidates (L42: not fixed)

1. **`compare_render_instructions` passes when only instruction parameters differ**: after `actual != expected`
   it asserts the size instruction, the count and the type list only (`tests/rendering_regression.py`). A
   changed colour, matrix or clip passes the regression. Pre-existing (test).
2. **The render image measurement counts changed pixels on the luma of the difference above a threshold**, so a
   1-level colour change can count as unchanged; only `max_abs_error` sees it. Pre-existing (test); the exact check
   above does not use it.
3. Upstream's `test_signature_widget_local_form_keeps_page_text_unchanged` passes before #493 too (upstream added
   it as a guard). Upstream; kept as ported.

### How to rebuild

- Build: as agent 1's, in `/tmp/upstream-port/agent2/build`, `make -j10`.
- Package copy: `/tmp/upstream-port/agent2/pkg.sh <repo>`; run tests with `.venv/bin/pytest` (not `python -m
  pytest`, which puts the repo's in-tree `docling_pdf` first), `PYTHONPATH=/tmp/upstream-port/agent2/pkg
  --import-mode=append` and `DOCLING_PDF_RESOURCES=<repo>/docling_pdf/pdf_resources`.
- In-tree binaries: `/tmp/upstream-port/agent2/swap-in.sh <repo>` (done: the in-tree `docling_pdf/` holds the
  commit-3 build).
- Checks: `PYTHONPATH=<pkg>:. .venv/bin/python /tmp/upstream-port/agent2/scripts/diffs2.py <out.jsonl> [doc.pdf …]`
  (rows `route: exact` are the pixel check), then `attribute_rows.py` (on the rows without `exact`) and `per_pr.py`;
  `exact_bi.py` and `exact_lazy.py` take `/tmp/upstream-port/agent2/pages493.json` (the 38 new, 454 changed and 17
  #493 instruction/bitmap files).
- Dataset: `.references/docling-pdf-dataset/` is the commit-1 build; to rebuild, empty target, the command above.

### Hand-over for agent 3 (#501, then #503, #516; L271)

- **Start state:** HEAD is this section's commit; in-tree binaries = that build. The regression's remainder is
  exactly the table above, and every render, instruction and bitmap reference already matches exactly, so after
  #501 each render page must stay pixel-identical (re-run `diffs2.py`; any `exact` row other than `equal` is a
  regression of #501's port).
- **#501 builds on #493's lines** in `shape.h`, `text.h`, `stream.h`, `page_xobject_image.h` (L270): they are now in
  the tree exactly as upstream has them (adaptations only the locale-safe reads in `page_shading.h`, the
  `getStreamData()` call and the dropped `qpdf_compat.h`), so #501's hunks should apply as on upstream.
- Expected after #501: 0 `rendering_mode` differences, the two line splits fixed; then #503's 40 and #516's 3 pages.

### Hand-over for the picture-page agent (Q125, L270)

- **Snapshot:** this section's commit (`git archive <sha>` into `/tmp/upstream-port/…`); build with the cmake line
  above outside the checkout. The binaries of that build are also the in-tree ones now.
- **Pages:** the 38 new #493 pages and the 454 changed render pages (`/tmp/upstream-port/hf/render_changed.txt`,
  and `pages493.json` here: keys `new`, `changed`, `bi_changed`); the image picture page for the 7 bitmap pages
  (`bi_changed` with kind `bitmaps`). docling-pdf equals upstream main's references on all of them, eager and lazy,
  so its column equals upstream main's pixel for pixel.

## Agent 3 — #501, #503, #516

macOS arm64, fresh Release build `/tmp/upstream-port/agent3/build` (agent 1's cmake line); scratch, logs and scripts
under `/tmp/upstream-port/agent3/`. Started at `79a75d6` with agent 2's in-tree binaries.

### Commits

- `f2fcd3e` feat(text): port upstream #501's per-glyph visibility core
- `f06c69e` feat(api): text visibility and detect_occluded_text in four languages (#501, Q120-Q122)
- the commit with this section: fix(text): port upstream #503's right-to-left line runs and #516's zero-width
  non-joiner

### What each ports

| Commit | Upstream | Code | Tests |
|---|---|---|---|
| 1 | #501 core | `text_visibility_tracker.h` (new), `stream.h` (paint reports, `apply_text_visibility()`), `shape.h`, `text.h` (`rendering_mode` starts at 0, Q119), `page_xobject_image.h`, `cells.h` (words and lines split by visibility class), `page_cell.h`, `enums.h`, `config.h` (`do_detect_occluded_text`), `parse.h`; `page.h` calls `apply_text_visibility()` at the end of the content decode; `page_storage.h`'s `intersects` (chars) skips every cell that is not painted (upstream's `page.h` hunk, moved where docling-pdf keeps it). The `rendering_mode` spec row and conformance row (`slice.pdf` char 0: −1 → 0) and `test_unit_native_conformance.py`'s `== -1` change here, with the behaviour | upstream's `test_unit_invisible_text_cells.py` (12) on `page.cells(...)` |
| 2 | #501 public API (Q120, Q121, Q122) | C: `DPDF_TEXT_VISIBILITY_PAINTED 0` … `_OCCLUDED 5`, the cell column `visibility` (I32, appended after `artifact_subtype`), `dpdf_request_set_detect_occluded_text`; C++: `enum class TextVisibility`, `CellTable::visibility()`, `DecodeOptions::detect_occluded_text`; Python: `TextVisibility` (`IntEnum`), `Cell.visibility` returns it, the column, `detect_occluded_text=` on `PageRequest.all/pages/range` and `PdfEditor.page`, the stub regenerated; Rust: `#[non_exhaustive] enum TextVisibility` with `from_code`/`code` and `Unrecognized(i32)` (as `EncryptionMethod`), `CellTable::visibility()`, `DecodeOptions::detect_occluded_text`, `bindings.rs` regenerated with the pinned bindgen 0.66.1 (`ubuntu:noble` container; the diff is exactly the six constants and the setter, so no earlier drift). Spec §6.1 option row, §8.1 `visibility` row, `intersects` row; README (options list, "Hidden text"); `docs/editing/pages.md` and `docs/editing.md` show the filter on `visibility` (Q122: no editor call). `run_scaling --detect-occluded-text` for the cost measurement | upstream's `test_unit_text_visibility.py` (24; `do_detect_occluded_text` → `detect_occluded_text`, names compared as upstream's: `clip_only` reads `clip-only`) and `test_unit_pdf_editor_invisible_text.py` (5, on the filter over `editor.page(n).cells(...)`; upstream's argument-check case of the removed call has no counterpart); 13 conformance rows on a new fixture `visibility.pdf` (`make_fixtures.py`): the three words' visibility 0/1/5, a char and a line row, `detect_occluded_text=0`, `keep_shapes=0 keep_clips=0`, `rendering_mode` 3, four `intersects` rows; runners: C (`DPDF_FLAG`), C++ and Rust option maps, Python generic |
| 3 | #503, #516 | `cells.h` (`collect_line_runs()`, `continues_line()`, the neutral order in `finish_text()`; #516's `attach_zero_width_non_joiners()`, `trim_zero_width_non_joiners()`), `string.h`, `pdf_sanitators/constants.h` (U+200C no longer removed) | `test_regression_cell_contraction.py` (+7 cases, `page.word_cells` → `page.cells(dp.CellKind.word_cells)`), `test_unit_rtl_line_runs.py` (5), `test_unit_zero_width_non_joiner.py` (4) |

**Merge.** Three-way per file (`git merge-file`, base `<pr>^`, theirs `<pr>`, ours HEAD) in
`/tmp/upstream-port/agent3/merge/` and `m3/`. #501: every file but `page.h` merged without a conflict; `page.h`
conflicted on one large region (docling-pdf moved code), so its two hunks were applied by hand (the
`apply_text_visibility()` call; the `intersects` hunk went to `page_storage.h`). #503 merged cleanly; #516 conflicted
on one context region (the declaration of `sanitize_bbox()`, deleted in docling-pdf): the two new declarations kept,
`sanitize_bbox()` left out. Check: for each file, the sorted added and removed lines of `git diff HEAD` equal
upstream's (`git diff <pr>^ <pr>`, #503 and #516 summed for `cells.h`): **identical** for all 13 source files (11 of
#501, 3 of #503/#516). Skipped as briefed: pybind, `docling_parse/*.py`, the editor half (`exported_text_cell.h`,
`docling_editor.h`, `edit.h`, `edit_bindings.h`; Q122), the workflow, `tests/constants.py`, the page selection
(agent 1), `test_regression_threaded_parse.py` (gone), the streaming changes of `test_regression_threaded_render.py`.

### Tests run

| Check | Result |
|---|---|
| build (Python module, C API, threaded tests), each commit | ok, no warning from `src/` |
| commit 1: `test_unit_invisible_text_cells.py` + `test_unit_native_conformance.py` | 1290 passed, 26 skipped; the new file fails 7 of 12 on the pre-#501 binaries |
| commit 1 neighbours (17 unit files on cells, clips, text, duplicates, marked content, ActualText, widgets, Type 3; without the not yet working `test_unit_text_visibility.py`) | 200 passed |
| commit 1: the four #501 pages (`diffs2.py` on `10749817875312063576_009.pdf`, `redp5110_sampled.pdf`, `TSX_TSB_2004.pdf`, `page_98.pdf`) | no parse, instruction, bitmap or render difference; every render `exact: equal` |
| commit 2: `test_unit_text_visibility.py`, `test_unit_invisible_text_cells.py`, `test_unit_native_conformance.py`, `test_unit_pdf_editor_invisible_text.py` | 1332 passed, 26 skipped (one new row first failed: a `keep_shapes=0` request is refused as renderable, so the row says `renderable=0`); the two ported #501 files fail 29 of 29 on the pre-#501 binaries |
| ctest (C ABI consumer, comma locale, C++ SDK conformance, threaded) | 14/14 (after raising the C runner's row cap, below) |
| `cargo test` 1.100.1 and 1.75 | 30 passed each; `rustfmt --check` clean |
| commit 3: `test_unit_rtl_line_runs.py`, `test_unit_zero_width_non_joiner.py`, `test_regression_cell_contraction.py` | 40 passed; 14 fail on agent 2's binaries |
| commit 3 neighbours (25 unit files: the commit-1 set plus the RTL, joiner and visibility files) + `test_unit_native_conformance.py` | 1561 passed, 26 skipped |
| `pre-commit run --files` per commit (`UV_NO_SYNC=1`) | clean (ruff reformatted commit 3's ported test once; rerun clean before the commit) |

### Occlusion cost (Q121, measured before commit 2)

The performance benchmark's native executable (`run_scaling`, `--mode parse --threads 1`, word and line cells on)
over `tests/data/regression` (490 documents, 6,908 pages), detection on and off alternating, three runs each:

| Shapes | `detect_occluded_text` on (s) | off (s) | Cost |
|---|---:|---:|---:|
| off (clips on, `run_scaling`'s default) | 182.6, 184.4, 184.2 (mean 183.8) | 183.9, 182.9, 183.3 (183.4) | **+0.2 %** (0.06 ms/page) |
| on | 184.8, 184.2, 184.2 (184.4) | 184.9, 183.7, 183.6 (184.1) | **+0.2 %** (0.05 ms/page) |

The difference is below the run-to-run spread (about 1 %). `detect_occluded_text=False` switches only the occlusion
part; the rest of #501's tracker (rendering mode, clip, alpha) always runs. For scale, all of #501 against agent 2's
build (same command, two runs each): 181.0, 181.8 s before, 182.8, 183.6 s after: **+1.0 %**. (An earlier single run
of the same command took 82 s; the machine was slower for the whole measurement, consistently for every run.) Not
large, so not asked again (Q121).

### Visibility against upstream main

PyPI's docling-parse 7.29.0 (upstream up to `8e01591`: #501 and #503, not #516) in its own venv
(`/tmp/upstream-port/agent3/upvenv`), read through upstream's raw decoder (`_ensure_page_decoder(p,
ContentConfig()).get_char_cells()` … `.visibility`, `DecodeConfig()` defaults), against docling-pdf's `Cell.visibility`
with the default `PageRequest` (`scripts/vis_upstream.py`, `vis_dpdf.py`, `vis_compare.py`):

- **The four pages of scoping §4**, every char, word and line cell compared as (text, visibility, `rendering_mode`)
  in order: **equal** on commit 2's and on commit 3's build. Counts: `10749817875312063576_009.pdf` p6 1,778 chars
  (12 occluded), 342 words, 58 lines (1 occluded: the split `UNESCO` line); `redp5110_sampled.pdf` p5 1,300 chars
  (10 occluded), 218 words, 24 lines (1 occluded: `Chapter 1.`); `TSX_TSB_2004.pdf` p21 3,504 chars (3,058
  occluded), 555 words, 154 lines (132 occluded); `page_98.pdf` p1 3,232 chars (125 clipped out), 525 words, 79
  lines (4 clipped out).
- **Every page of `tests/data/regression`** (6,908 pages, `vis_all_up.py`, `vis_all_dp.py`), compared as the
  sequence of (visibility, `rendering_mode`) per cell kind (text left out: 7.29.0 lacks #516): **0 of 20,724 page
  kinds differ**. Chars: 12,606,294 painted, 48,618 invisible, 9,919 occluded, 8,761 clipped out, 4 transparent, no
  clip-only; non-painted text on 465 pages; no `rendering_mode` −1 left.

### Remaining difference list (after commit 3): none

The regression on the new references, run once on the commit-3 build: `test_regression_parse.py` and
`test_regression_threaded_render.py` **13 passed, 0 failed** (agent 2 ended at 2 failed with 2,777 page kinds).
The per-page driver (`diffs2.py`, `end.jsonl`): **no parse, `rendering_mode`, text-line count, instruction, bitmap or
image row on any page**, and **1,076 of 1,076 scale-2 eager renders pixel-identical** with the references (`exact:
equal`), so #501 changed no render. Agent 2's 911 pages are closed: the 908 #501 pages (`rendering_mode`, the two line
splits `10749817875312063576_009.pdf` p6 and `redp5110_sampled.pdf` p5, the two new pages), #503's 40 and #516's 3.

The driver's analysis-only `textline-exact` route (an exact string comparison of the text-line export with the
reference `.txt`, stricter than the regression) still lists 16 page kinds on two documents, the same 16 as in agent
2's run, so not from this port: `font_10.pdf` p1 (char) and `921843749409059316-11.pdf` pp. 3, 5, 8, 10, 11 (char,
word, line). Both are artifacts of the script: it reads the `.txt` with universal newlines, so a `\r` inside a cell's
text reads as `\n` (with `newline=""` `font_10.pdf` p1 is equal), and it parses without `keep_glyphs`, so
`921843749409059316-11.pdf` gives U+FFFD where the reference, written with `keep_glyphs`, has `GLYPH<45>`; the
regression test reads both as written and passes. **Nothing is unexplained.**

### Backlog candidates (L42: not fixed)

1. **The C conformance runner holds a fixed number of rows** (`tests/c/c_consumer.c` `MAX_ROWS`, 1280, shared by
   `slice.tsv`, `editor.tsv`, `editor4f.tsv`); this port's 13 rows passed it, and the runner then refused the next
   file's line with "expected 5 tab-separated fields", which names neither cause. Raised to 1536 in commit 2 (a test
   runner's buffer, not a product limit, L188); a growing array or a message naming the cap would end it.
   Pre-existing (test).
2. `diffs2.py`'s `textline-exact` route (above): read the `.txt` with `newline=""` and parse with `keep_glyphs`, as
   the regression does. Pre-existing (local analysis script, not in the repo).
3. Python's `Cell.visibility` converts through the `IntEnum`, so a value newer than the bindings would raise; Rust
   has `Unrecognized(i32)`, C and C++ read the integer. Bindings and library ship together, so unreachable today.
   Introduced (Q120's `IntEnum`); for the ABI freeze (§1.6).
4. `scripts/benchmarking/run_performance_benchmarking_with_docling_settings.py` still filters cells on
   `rendering_mode` (`_INVISIBLE_RENDERING_MODES`), as Docling did; with #501, `visibility` is the field to read. For
   the Docling integration (L192), not this step. Pre-existing.

### For the owner

- **Placement of the `rendering_mode` rows.** The brief put the `rendering_mode` spec row in commit 2; it went into
  commit 1 with the behaviour change (and the `slice.pdf` conformance row and one Python assertion), so every commit's
  spec and tests stay true.
- **Names.** C `DPDF_TEXT_VISIBILITY_*` (0–5 in upstream's order), C++ `TextVisibility::painted` … `occluded`,
  Python `TextVisibility.clip_only` and `clipped_out` (upstream's `clip-only`, `clipped-out` are not identifiers),
  Rust `ClipOnly`, `ClippedOut`. The column is appended after `artifact_subtype`, so the earlier field order is kept.
- **Option name** `detect_occluded_text` (upstream's `do_` prefix dropped, as for `char_normalization`), also on
  `PdfEditor.page(...)`, whose keywords are the request's.
- **Q122.** Upstream's `get_invisible_text_cells` is not added; its tests are ported onto the documented filter. Its
  last case (an unknown unit, a page past the end) has no counterpart and is left out.

### How to rebuild

- Build: agent 1's cmake line in `/tmp/upstream-port/agent3/build`, `make -j10`.
- Package copy: `/tmp/upstream-port/agent3/pkg.sh <repo>`; tests with `.venv/bin/pytest`,
  `PYTHONPATH=/tmp/upstream-port/agent3/pkg --import-mode=append`, `DOCLING_PDF_RESOURCES=<repo>/docling_pdf/pdf_resources`.
- In-tree binaries: `/tmp/upstream-port/agent3/swap-in.sh <repo>` (done: the in-tree `docling_pdf/` holds the
  commit-3 build).
- Rust: `DOCLING_PDF_LIB_DIR` and `DYLD_LIBRARY_PATH` = the build folder, `cargo test` in `rust/` with the 1.100.1 or
  1.75 toolchain. Bindings: `rust/docling-pdf-sys/bindgen.sh`'s command in an `ubuntu:noble` container with apt's
  bindgen 0.66.1 (header in on stdin, `bindings.rs` out on stdout).
- Stub: `python -m nanobind.stubgen -q -m docling_pdf._native -o <out>` run outside the repo with the package copy
  first on `PYTHONPATH` (inside the repo it imports the in-tree module).
- Checks: `diffs2.py` as agent 2's; the cost run `scripts/occl_cost.sh <repo>`; the visibility check
  `upvenv/bin/python -I scripts/vis_all_up.py <out> <repo>/tests/data/regression`, `vis_all_dp.py` with the package
  copy, then compare (the four-page form: `vis_upstream.py`, `vis_dpdf.py`, `vis_compare.py`).

### Hand-over for the gate

- **State:** HEAD is this section's commit; in-tree binaries = its build. The core lane is done: the regression has
  0 differences, so the chores lane's bo20 run is due (L271).
- **Gate runs:** the full suite, ctest, `cargo test` (1.100.1, 1.75), pre-commit over all files, the bindgen drift
  check (this commit's `bindings.rs` came from the pinned generator, so it should be clean). The Windows and Linux
  builds were not run by this agent.
- **For the output-change page (L139, L143):** `rendering_mode` 0 where no `Tr` was set (Q119); the two #501 line
  splits; #503's and #516's 43 pages; all equal upstream main's references.

## Gate

macOS arm64, Apple clang, the in-tree `.venv` (CPython 3.15), Rust 1.100.1 and 1.75. A fresh Release build of HEAD
`8e2a0d1` (agent 1's cmake line: C API, Python, threaded tests) in `/tmp/upstream-port/gate/build`, no warning from
`src/`; package copy `/tmp/upstream-port/gate/pkg`, cargo targets `/tmp/upstream-port/gate/cargo-target-*`, logs under
`/tmp/upstream-port/gate/logs/`. The commits after agent 3's code commit `fe13378` touch `docs/` only. **The fresh
build's binaries are in `docling_pdf/`** (swapped in with the build-folder rpath removed, `@loader_path` kept; agent 3's
binaries of the same code saved in `/tmp/upstream-port/gate/orig/`). Each check ran once (L40); the other checks ran
before the suite, pre-commit after it, nothing beside it.

### Results, against 5c part 3's last baseline (third fix-up, `1e5e6a3`)

| Check | Result | 5c part 3 | Change |
|---|---|---|---|
| `UV_NO_SYNC=1 DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources uv run pytest tests -p no:cacheprovider -q -rfE` | **2,897 passed / 2 failed / 30 skipped**, 9 min 24 s | 2,673 / 2 / 30 | +224 passed, below |
| the 2 failures | the known launcher-cache tests in `test_unit_performance_report.py` (`[compatible-…]`, `[after-sync-…]`) | the same 2 | pre-existing (environment) |
| regression on the new references (`test_regression_parse.py`, `test_regression_threaded_render.py`, in the suite) | **13 passed, 0 failed**: 0 differences | — | as agent 3's end run |
| ctest (serial) | **14/14** | 14/14 | — |
| C runner (`c_consumer`), comma-locale C runner (`LC_ALL=de_DE.UTF-8 … locale`), C++ runner (`sdk_conformance`) | **1,289 rows, 0 failures** each (C++ "+ closed") | 1,276 | +13: agent 3's `visibility.pdf` rows |
| Rust conformance (in `cargo test`) | **1,289 rows, 0 failures**; 6 inputs Rust's types refuse; 26 rows C and C++ only | 1,276 | +13 |
| Python conformance (`test_unit_native_conformance.py`, in the suite) | **1,289 rows** (1,263 passed, 26 C/C++-only skipped) + 28 other tests: 1,291 passed, 26 skipped | 1,276 rows | +13 rows |
| `cargo test --locked` 1.100.1 / 1.75 | **30 passed** / **30 passed** | 30 (1.100.1) | — |
| Q93 route matrix (`mnew.py`) | **1,043 pairs, 0 mismatched** | 1,043, 0 | — |
| `DPDF_API` functions in `include/docling_pdf.h` | **207** (+ the private `dpdf_private_page_render_export`); the built library exports 208 `dpdf_` symbols | 206 + 1 | +1: `dpdf_request_set_detect_occluded_text` (#501, agent 3 commit 2) |
| bindgen drift (bindgen 0.66.1, `rustc`, `rustfmt` from apt in a new arm64 `ubuntu:noble` container, `--memory 2g`, `--rm`; header in on stdin, output out on stdout, `bindgen.sh`'s flags) | **byte-identical** to `rust/docling-pdf-sys/src/bindings.rs` (2,313 lines, `cmp`) | identical (2,300 lines) | +13 lines: agent 3's six constants and setter |
| `UV_NO_SYNC=1 uv run pre-commit run --all-files` | all 5 hooks pass, no file changed | pass | — |

**The +224 passed**, all from the port's tests (per file, from the suite's JUnit report; they add up exactly):
new files 100 (`test_unit_inherited_page_attributes` 39, `test_unit_text_visibility` 24,
`test_unit_invisible_text_cells` 12, `test_unit_pdf_editor_invisible_text` 5, `test_unit_rtl_digits` 5,
`test_unit_rtl_line_runs` 5, `test_unit_zero_width_non_joiner` 4, `test_unit_actualtext_marks` 3,
`test_unit_off_page_content` 3); new cases in existing files 124 (`test_regression_lazy_render` +64, the four
synthetic #493 documents at 16 cases each; conformance rows +13; `test_unit_overprinted_text` +11;
`test_regression_cell_contraction` +7; `test_unit_tounicode_fallback` +6; `test_unit_indexed_images` +6;
`test_unit_ccitt_images` +4; `test_unit_shadings` +3; `test_unit_invalid_font_metrics` +2; one each in
`test_unit_groundtruth_page`, `_colorspaces`, `_appearance_streaming`, `_clipping`, `_image_decode`,
`_pdf_editor_render`, `_transparency`, `_type3_fonts`). The skipped count is unchanged (the 26 C/C++-only rows and
the 4 earlier skips).

### The route matrix against 7.28.0 and 7.29.0

The matrix itself (every route against eager at the same scale, within docling-pdf) has 0 mismatches. Its 364 values
against 7.28.0's renders: 273 equal the third fix-up's, and **91 differ, all on `2206.01062.pdf` pp. 1 and 4**: there
the eager render at a scale, rendered at that scale, no longer equals 7.28.0 (p. 1: 1–2 pixels; p. 4: 123, 238,
1,039, 482 pixels at 0.5, 1, 1.5, 2). These are #493's render fixes. Checked against upstream: 7.28.0's script
(`m728.py`) run on PyPI's docling-parse 7.29.0 (agent 3's venv), then the matrix against those renders: eager at a
scale, rendered at that scale, **0 on every page** (28 of 28), and **all 364 values equal the third fix-up's values
against 7.28.0, one for one**. So the L242 classes A–D are unchanged against upstream, and the 91 changed values are
upstream's own output change (accepted, Q130, L276); `2206.01062.pdf`'s scale-2 renders are also among the 1,076
pixel-identical references of agent 3's regression run.

### A harness incident (dataset restored, no effect on the results above)

To split the count change per file, the gate first collected the 5c part 3 tip's test tree (`git archive 1e5e6a3
tests`) with `tests/data` linked to the checkout's. The old tree's `data_utils.ensure_test_data_downloaded()` saw its
old pin (`7f1cfbf1`) and re-downloaded the checkout's `tests/data` at that revision while the first suite run was
going. That run was stopped (its results are not used), the link removed, and `tests/data` re-downloaded at the pin
(`1873f15f`) with the same function. Check with the dataset build's `source_check()`: **8,754 of 8,754** files of the
revision present, every one downloaded at `1873f15f` with its content equal to the revision's hash; the revision has
no file that 7f1cfbf1 has and it lacks, so no stale file is left (the other local files are test outputs under
`visualizations/` and `groundtruth_delta/`). The reference tests read `.references/docling-pdf-dataset/`, which the
download does not write. The full suite above ran after the restore. The per-file split was taken from the JUnit
report and the agents' sections instead.

### Not run

- Windows and RHEL: not part of this gate; they belong to 5d's sessions (L62).
- The timing benchmark (not beside the suite, by the brief); the 7.28.0 parity runs (agent 3's regression run and
  the visibility check against 7.29.0 cover the port).

### Backlog candidates (L42: not fixed)

- `tests/data_utils.py` re-downloads `tests/data` at the pin of whichever test tree runs, so collecting an older
  checkout's tests against a shared `tests/data` silently rewrites it (above). A test or analysis run on another
  revision needs its own `tests/data`. Pre-existing (test harness); a note in `tests/README.md` or a refusal when the
  marker names a newer pin would end it.
- No new failure, no fix commit: nothing introduced by the port and nothing blocking the gate.
