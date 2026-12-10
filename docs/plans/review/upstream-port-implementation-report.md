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
