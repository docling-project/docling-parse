# Last upstream port: scoping (L292, L301)

Read-only scoping of the three docling-parse commits merged after the previous port's end (`a7fab1c`, #516).
`upstream/main` is at `d22e071` (the 7.29.1 version bump, nothing to port; docling-pdf keeps its own version, L290,
L301). Method as in `review/upstream-port-scoping.md`; rules L139, L143, L276 (Q130), L42, L301.

Evidence: read from the commits (`git show`), from docling-pdf's code at `81568d0`, and from small probes run against
the in-tree build in `docling_pdf/` (built 2026-12-11 for the CLI step) in a scratch folder under `/tmp`. The dataset
delta is from the Hugging Face compare API between the three pins, and a few reference files were downloaded to
compare them. Nothing was built, and no tracked file was changed except this report.

## 0. Summary

| Commit | Output change | Pin | docling-pdf today | Where it maps |
|---|---|---|---|---|
| `06c9034` #518 RTL runs of mixed Persian and Latin digits | yes: word and line cells on 12 reference pages | `1873f15f` → `25389062` | **has the bug** (probe: 2 of the 3 new upstream cases fail) | `src/parse/page_item_sanitators/cells.h`, `collect_line_runs()` |
| `03e97a3` #521 non-ASCII password for RC4 and AES-128 | none | none | **already fixed** since 4f.1 (L110): every opener tries the prepared alternatives (probe: RC4-40, RC4-128, AES-128 and AES-256 all open with `pässwörd` in Python, `page_count`, the editor and the CLI) | nothing to change in code; port the tests only |
| `60a43e4` #519 drop shapes entirely outside the page bounds | yes: the shapes table on 23 reference pages | `25389062` → `f6556eca` | **has the bug** (the same no-op filter as 7.28.0; probe: no shape dropped) | `src/parse/page_item_sanitators/page_dimension.h`, `sanitize(page_item<PAGE_SHAPES>&, …)`; `page_shapes.h`; `page_shape.h` |

One reference rebuild from the latest pin `f6556eca7f357ef6057b33732c75287867bb500b` (L301). 35 of the 1,076 parse
references change (12 from #518 with their 12 `.line.txt` and 12 `.word.txt` files, 23 from #519). No PDF is added,
no render, instruction or bitmap reference changes, and the build script needs no change. No API changes in any of
the four languages or the CLI. #521 does not touch the wrong-password message (B128).

## 1. The commits

### 1.1 `06c9034` #518: join right-to-left runs of mixed Persian and Latin digits

**What it changes** (`src/parse/page_item_sanitators/cells.h`, the line-run merge of #503 and #516 in
`collect_line_runs()`):

1. `extent` gets `mixed_direction` and `digits_only`. `measure` sets `digits_only` when every cell's text is valid
   UTF-8 made only of digits (`utils::string::is_digit_char`). A run with right-to-left glyphs and no left-to-right
   letter (`rtl > 0 and strong == 0`) is now right-to-left (`kind = 1`, `mixed_direction`), as when `2 * rtl > n`.
   Before, "۳0" (one Persian and one Latin digit) was not right-to-left, so its runs were never joined.
2. The gap rule: consecutive runs keep `[-adv, 4·adv]`, but when both runs are digits only and one is mixed
   (`numeric_fields`), the upper bound is `0.5·adv`, so calendar entries on one baseline stay apart. Runs painted
   apart now use `[-0.5·adv, 0.5·adv]` (the same as the old `|gap| ≤ 0.5·adv`).
3. After the pieces are sorted: a space painted before and on top of a right-to-left glyph (same origin within
   1e-3, earlier `instr_count`), sorted between that glyph and its touching continuation, is rotated to the glyph's
   visual left, together with the glyph's attached marks.

**Tests:** `tests/test_unit_rtl_line_runs.py`: one more case in `test_word_runs_of_rtl_line_are_joined` (the date
1405/08/30, Persian and Latin digits mixed, each number and slash in its own run), and two new tests,
`test_mixed_digits_in_adjacent_calendar_entries_stay_apart` and
`test_overlaid_space_separates_words_after_joining_rtl_runs`. The `GLYPHS` table gains 9 codes.

**Output change:** yes. The new pin `253890626e9dbeee7a017b357f1361cd29feb6f8` changes 12 parse references
(`word_cells` and `textline_cells` only; `char_cells` are the same, checked on `right_to_left_04.pdf` p1 and
`069af5ebf89bc7b3_0030.pdf` p1) and their `.line.txt` and `.word.txt` files. The pages are `069af5ebf89bc7b3_0030`,
`17791c05056ff856_0022`, `4796728975040539044-1`, `9528c2089295e005_0001`, `b766d7d18edf92b1_0002`,
`baf6f228d11953b9_0052`, `bc28af92f730f7a4_0001`, `dd2cc16445584ea7_0017`, `ead2c552b489aac1_0004`,
`ec62f8dc0265e965_0018`, `f41b4838d5d45f01_0004` and `right_to_left_04`, all page 1. Example:
`(دوران افتخار:`, `2۲`, `.)` become one line `(دوران افتخار: 2۲).`. The revision also deletes the top-level
`diff.sh`, which docling-pdf's dataset does not copy.

**Pin:** `1873f15f53526f032db7814eb2bedb5dc65f6563` → `253890626e9dbeee7a017b357f1361cd29feb6f8`.

**Mapping:** `src/parse/page_item_sanitators/cells.h`, `page_item_sanitator<PAGE_CELLS>::collect_line_runs()`
(`:1456`):

- hunks 1 and 2 (struct and `measure`): `:1615` (`struct extent`), `:1616–1630` (the cell loop; the `digits_only`
  check goes before `e.left = …` at `:1630`), `:1639` (the kind rule);
- hunk 3 (the gap rule): `:1663–1676`. docling-pdf renamed upstream's `near` to `close_enough` at `:1669`, `:1673`
  (L294: `<windows.h>` defines `near` as an empty macro). **Upstream's new code brings `near` back**
  (`const bool near = min_gap <= gap and gap <= max_gap;`), so the port must keep `close_enough`. This is why
  `git apply` refuses hunk 3. The other three hunks apply with an offset of −27 lines;
- hunk 4 (the overlaid space): after the piece sort, just before `run_cells = std::move(sorted);` (`:1806`).

Every helper it calls exists in docling-pdf with upstream's signatures: `is_semantic_space` (`:304`),
`word_baselines_compatible` (`:543`), `forward_gap` (`:360`), `cell_advance_length` (`:290`), `mark_lies_on`
(`:344`), `is_attached_mark` (`:328`), `utf8::is_valid`/`utf8::next`, `utils::string::is_digit_char` (already used
at `:2205`).

**docling-pdf has the bug** (probe on the in-tree build, with the test module's `_parse` and the 9 extra codes):
the date case gives 6 lines `['تا', '۳0', '/', '0۸', '/', '140۵']` instead of one; the overlaid-space case fails
both its word and its line assertion; the calendar case already passes (it guards against a too-wide join).

**Test port:** docling-pdf's `tests/test_unit_rtl_line_runs.py` already wraps `_parse` for the native API (`Cells`
with `word_cells` and `textline_cells`), so the upstream cases port as they are: the 9 `GLYPHS` codes, the new
parametrized case and the two tests (+3 tests).

### 1.2 `03e97a3` #521: open RC4 and AES-128 PDFs with a non-ASCII password

**What it changes (upstream):** only Python. `docling_parse/pdf_parser.py` gains `_load_with_password()`, which tries
`_pdf_password.input_passwords(password)` in order (SASLprep UTF-8 first, then Latin-1 and the raw UTF-8 for
non-ASCII text) until one load succeeds. Before, upstream's loaders passed the text password only once, so RC4 and
AES-128 files (whose revisions expect Latin-1) refused a non-ASCII password. It is used in the plain and the
threaded parser, for paths and for `BytesIO`. `_load_document*` now also accept `bytes`.

**Tests:** `tests/test_unit_load_failure_reason.py`: wrong password parametrized with `"not-it"` and `"wröng"`;
new `test_non_ascii_password_loads` over `RC4-128`, `AES-128` and `AES-256` with `"pässwörd"`; the damaged-document
test parametrized with `None` and `"pässwörd"`. `_encrypted_pdf` takes an `algorithm`.

**Output change:** none. **Pin:** none.

**Mapping: docling-pdf already has the fix.** In 4f.1 (L110), docling-pdf moved password preparation into the
native library: `src/capi/pdf_password.h:135` `input_passwords()` is a rule-for-rule port of
`_pdf_password.input_passwords`. `set_password()` (`src/capi/docling_pdf.cpp:1346`, `:1360`) prepares the primary
password and its alternatives once, when a source is made (`dpdf_source_from_file` `:1380`, `dpdf_source_from_bytes`
`:1394`). Every opener tries the alternatives in order, and the next one only after a wrong password:

- the parser's load: `src/engine/docling_threaded_base.h:312–340` (loop at `:332`), called from
  `docling_pdf.cpp:1457`;
- `dpdf_page_count`: `docling_pdf.cpp:1269`;
- the editor's open: `src/engine/docling_editor.h:860–887` (loop at `:880`), from `docling_pdf.cpp:2782`;
- an edit's source (`append` and the like): `source_arg()`, `docling_pdf.cpp:3007`.

This is exactly what #521 adds upstream, and it was there before. The conformance slice already covers it in C,
C++, Python and Rust: `tests/conformance/slice.tsv:111–124`, `password_rc4.pdf` with text `é` (`t+c3a9`, opened
through Latin-1) and `password_aes256.pdf` with SASLprep. AES-128 is not a row there.

**Probe** (in-tree build, files written by pypdf 6.21.4 with `pässwörd`): RC4-40, RC4-128, AES-128 and AES-256 each
open in `Parser.load` (1 page), `page_count`, `PdfEditor(source=…)` (1 page, 1 word), and
`docling-pdf info --password pässwörd` (exit 0). `"wröng"` gives `PasswordError` with `password_supplied=True`;
garbage with `"pässwörd"` gives `DamagedError` (category `damaged`). So all upstream cases pass today.

**Test port (tests only, no code):** add to docling-pdf's `tests/test_unit_load_failure_reason.py` (one native
parser, not upstream's three parser kinds, as its comment says) the `algorithm` argument of `_encrypted_pdf`, the
`"wröng"` parameter, `test_non_ascii_password_loads` over the three algorithms, and the `"pässwörd"` parameter of
the damaged-document test (+5 tests). Keep docling-pdf's wording assertion (`"invalid password"`, L173 D4) and drop
upstream's `"incorrect"`. These tests pass on the old binary, so they are regression guards, not fix proofs. The
report should say so, and give the line references above as the proof that the fix was already in place.

### 1.3 `60a43e4` #519: drop shapes entirely outside the page bounds

**What it changes:** `page_item_sanitator<PAGE_DIMENSION>::sanitize(page_item<PAGE_SHAPES>&, …)` had a filter that
never dropped anything: `is_contained_in_boundary` is set to `true` in both branches. Upstream replaces it with one
stable compaction pass. A shape with no points is dropped. A shape whose bounding box is disjoint from the page box
(the page boundary, crop or media) is dropped, with inclusive bounds, so a zero-width rule on the edge stays. A
shape that crosses the page box is kept unclipped. The kept shapes are translated to the boundary origin as before,
and their order is kept. `page_shapes.h`: `erase(itr)` becomes `erase(first, last)`. `page_shape.h`: the empty
destructor is removed.

**Tests:** new `tests/test_unit_off_page_shapes.py`, 2 tests (crop box: disjoint shapes dropped, order and
coordinates kept, a full-bleed rectangle and an edge rule kept; media box: only the shape outside the media box
dropped).

**Output change:** yes, the shapes table only. The new pin `f6556eca7f357ef6057b33732c75287867bb500b` changes 23
parse references: `0060e2bf-aba6-417a-94a6-f6776664ad7d-2` p1, `11564548392525182445_007` p2, `1687911` pp. 8 and
43, `17068186561688296387-1` p1, `17898535961965146676-4` p1, `2232872` p1, `4335c9e5acb83235_0001` p1,
`6515533261975788184-1` p1, `8e4f27ceb074831c_0023` p1, `94546b71-46c8-4223-917a-91c3c46610c6-12` p1,
`TSX_TSB_2004` p21, `c9f1771acf9f7e29_0001` p1, `cropbox_versus_mediabox_01` p1, `cropbox_versus_mediabox_02`
pp. 1–3, two `dln_…` p1, `text_as_lines_01` pp. 1–3 and `text_as_lines_02` p1. On the three pages compared, only
`shapes` differs: 2,038 → 1,920, 184 → 115 and 231 → 61 shapes. The new list is an ordered subset of the old one,
and the new `index` values are contiguous (0…n−1). So the converter's check `shapes[i].index == i`
(`tests/groundtruth_page.py:309`) still holds, and the conversion refuses nothing.

**Pin:** `253890626e9dbeee7a017b357f1361cd29feb6f8` → `f6556eca7f357ef6057b33732c75287867bb500b`.

**Mapping:**

- `src/parse/page_item_sanitators/page_dimension.h:241–284`, byte-identical to upstream's pre-fix code, so the hunk
  applies cleanly. Called once, from `src/parse/pdf_decoders/page.h:375`, after `rotate_contents()` and the cell
  sanitizer, the same place as upstream;
- `src/parse/page_items/page_shapes.h:36`: `erase(itr)` → `erase(first, last)`. The only caller of the old form is
  the sanitizer (`page_dimension.h:282`). The other containers' `erase(itr)` stay;
- `src/parse/page_items/page_shape.h:17`, `:123`: the empty destructor is removed. docling-pdf already removed it
  from `page_shapes.h`. The hunk applies with an offset; docling-pdf's other changes there (const-ref getters,
  `clear_segments()`) are not touched.

**docling-pdf has the bug** (probe on the in-tree build, the upstream test page): crop box gives 5 shapes instead of
upstream's 3 (the two lines above the crop box and the one above the media box are kept); media box keeps the line
above the media box.

**What follows the change in docling-pdf (no extra code):** the shapes table (`docling_pdf.cpp:2119`) and its bounds
columns (`:2482`). Both read the decoder's `page_shapes` after the sanitizer, through `page_storage.h:35`, so they
lose the off-page shapes. `shape_lines`, `connected_shape_bounds` and `intersects(…, SHAPES)` do not change: they
read the shape render instructions (`page_storage.h:362`, `:444`, `:528`), which the sanitizer does not filter.
_(Corrected after the external review; `last-upstream-port-external-review-validation.md`.)_ Renders are not affected: the render instructions keep their own copy of each subpath (`src/parse/pdf_states/
shape.h:938–945`). Upstream changed no render, instruction or bitmap reference with this pin.

## 2. The dataset (one rebuild from the latest pin, L301)

The direct delta `1873f15f` → `f6556eca` is the union of the two steps; no file is in both. It contains:

- 35 parse references (`groundtruth/parser/*.py.json.gz`), 12 + 23, all already in docling-pdf's dataset, and all
  32 PDFs in `tests/regression_page_selection.py`;
- 24 textline files (`.line.txt`, `.word.txt`) of the 12 #518 pages;
- the deletion of `diff.sh` (a maintainer script);
- no new PDF, no render, instruction or bitmap reference, and no change to `tests/regression_page_selection.py`.

**Rebuild, as in the previous port** (`review/upstream-port-implementation-report.md` §Agent 1, "The dataset
rebuild"):

1. Bump `HF_DATASET_REVISION` in `tests/constants.py` straight to `f6556eca7f357ef6057b33732c75287867bb500b`. This is
   a tracked change. No intermediate pin (L301).
2. Move `tests/data` (at `1873f15f`) to `.references/tests-data.1873f15f/` and `.references/docling-pdf-dataset/` to
   `.references/docling-pdf-dataset.1873f15f/`. Move them aside, do not delete them: the script refuses a non-empty
   target, and a fresh download leaves no stale `diff.sh`. Then download `tests/data` at the new pin with
   `tests/data_utils.ensure_test_data_downloaded()`, which writes `.hf_revision` and the per-file metadata. That is
   about 3.6 GB on disk.
3. Run `DOCLING_PDF_GT_FORMAT=gz uv run --no-sync python scripts/tools/build_docling_pdf_dataset.py`, unchanged.
   Expected: 1,076 converted, 0 refused, 0 not at the revision, 7,493 copied, `ordered_annotation_boxes` 3 (Q126,
   the same three boxes; none of the 35 pages is one of them).
4. Check: compare the new dataset's file hashes against the old one's. Exactly the 35 converted records and 24 text
   files listed above may differ.

**Expected regression result:** 35 pages differ on today's code with the new references. After both code commits:
0 differences. Under Q130 (L276) that closes the output question: each change equals upstream main's new reference
exactly. Any other difference goes to the owner (L139, L143). Per L301, the regression runs once, at the gate, over
all three commits together. Checkpoint commits get a build and their own unit tests only.

## 3. Reach in the four languages and the CLI (U1)

| Fix | C ABI | C++ SDK | Python | Rust | CLI |
|---|---|---|---|---|---|
| #518 | no API change; word and line table values | — | — | — | `text`, `table` and `page` output follow |
| #519 | no API change; shapes rows and bounds follow (the instruction-based shape queries do not) | — | — | — | `table shapes` and `page` output follow |
| #521 | no change: `dpdf_source_from_*` already prepare the password and its alternatives | no change (wraps the C source) | no change (`Source.from_file`/`from_bytes` take `bytes | str`, already documented as "SASLprep, then Latin-1, then the raw UTF-8") | no change (`Password` → the same C call) | no change (`--password` is `Password::text`; probe: exit 0 on all four algorithms) |

No header, binding or `.pyi` change, so no bindgen run and no `cargo test` are needed (`rust/` is unchanged). The
spec (`docs/api/spec.md`) does not describe off-page shapes, so it needs no change. A Windows note for the deferred
Windows checks (L293): a non-ASCII `--password` passed through `wmain` was not tested on Windows. It is a CLI
argument encoding check, not part of this port.

## 4. B128 interplay

#521 does not touch the wrong-password message, upstream or in docling-pdf. Upstream's message comes from its Python
`PdfPasswordError` (`"incorrect"`). docling-pdf's comes from the engine: `"parsing of <n> from bytesio: invalid
password"` (`src/engine/docling_threaded_base.h:327`, B128). With a wrong non-ASCII password, docling-pdf tries up to
three candidates and reports the last one's error, with the same text (probe: `'parsing of 2 from bytesio: invalid
password'`). The ported tests assert only `"invalid password"` in the message and `password_supplied`, so they stay
valid if B128 is fixed later. B128 stays in the backlog (L42). The port does not need it.

## 5. Agent split, gate and review

**One writing agent** (estimate 120–180k tokens, well inside ~250k), serial commits on `docling-pdf`, each
`git commit -s -- <paths>`, built outside the checkout (`/tmp/lastport/…`):

1. `tests/constants.py`: pin → `f6556eca`, plus the dataset rebuild of §2. The dataset is local and git-ignored.
   Check: the manifest counts and the 35 + 24 changed files.
2. #518: `cells.h` (four hunks; keep `close_enough`), `tests/test_unit_rtl_line_runs.py`. Check: build, then the
   module's tests and its neighbours from the CLI gate's list of 75 text-cell tests. The new cases must fail on the
   old binary and pass on the new one.
3. #519: `page_dimension.h`, `page_shapes.h`, `page_shape.h`, new `tests/test_unit_off_page_shapes.py`, adapted to
   `dp.PageBoundary` and `page.shapes()` (as the probe did). Check: build, then the new file plus
   `test_unit_off_page_content.py`, `test_unit_shape_boundary_origin.py` and `test_unit_shape_queries_page_frame.py`.
4. #521: `tests/test_unit_load_failure_reason.py` only (§1.2). They pass on the old binary too; say so.
5. Report: `review/last-upstream-port-implementation-report.md`, with sections per commit, the rebuild, and how to
   rebuild. Then swap the final build into `docling_pdf/`.

No regression run per commit (L301).

**Gate** (a second agent, or the same one if its budget allows; the host's choice), fresh Release build of the last
code commit, each check once (L40):

| Check | Baseline (CLI step, `review/cli-implementation-report.md` §Gate and the fix-ups) | Expected |
|---|---|---|
| `UV_NO_SYNC=1 DOCLING_PDF_RESOURCES=<repo>/docling_pdf/pdf_resources uv run pytest tests -p no:cacheprovider -q -rfEs` | 3,075 passed / 2 failed / 30 skipped at the gate (derived), plus 2 CLI tests from the fix-ups (CLI modules 177 passed); no full run since | about +10 passed (#518 +3, #519 +2, #521 +5); the same 2 launcher-cache failures; 30 skipped |
| regression (`test_regression_parse.py`, `test_regression_threaded_render.py`, in the suite) on the new references | 13 passed, 0 differences (previous port) | 13 passed, 0 differences |
| ctest, serial: native C build without Python / Python-ON build | 19/19 / 17/17 | the same |
| C, comma-locale C, C++ conformance runners (in ctest) | 1,289 rows, 0 failures | the same (no new row) |
| `uv run pre-commit run --all-files` | pass | pass |
| `DPDF_API` count in `include/docling_pdf.h` | 207 + 1 private | the same |
| not needed | `cargo test`, bindgen drift, route matrix (no `rust/`, header or render change) | — |
| not run | Windows, RHEL (deferred, L293, L62) | — |

**External review (Codex, read-only)** should check that:

- the #518 and #519 code equals upstream's diff hunk for hunk, apart from `close_enough`, and that no `near` or
  `far` name is brought back into `src/`;
- #519 keeps the containers' other `erase(itr)` and changes nothing else in `page_shape.h`;
- the dataset manifest shows 0 refused and the changed files are exactly the HF delta; no reference file was edited
  by hand (L139);
- the regression shows 0 differences on the new references;
- the claim that #521 is already in place holds: every opener (parser load, `page_count`, editor open, edit
  `source_arg`, the CLI) tries the alternatives, and the ported tests exercise RC4 and AES-128 through the C ABI;
- the new tests fail on the old binary for #518 and #519;
- privacy (no local paths in the commits).

## 6. Open decisions for the owner

None of the port's choices needs the owner. Q130 (L276) settles the output changes (both equal upstream main's new
references exactly), L301 settles the dataset and the test plan, and #521 needs no code. One optional scope question
remains:

**Q-a: Fix B128 (the wrong-password message) in this step?**
Facts: #521 does not touch the message, and the port does not need the fix (§4). The fix is small and confined to
the engine (the load description at `docling_threaded_base.h:327`, plus any other opener that builds such a
description; not traced here). The message is printed by every language and by the CLI, so the CLI's tests and possibly some conformance rows
would change. The packaging step and 5d come next, and the first release is 0.1.0 (L290).
**Recommendation: no.** Keep this step a pure port (L42). Take B128 with the other CLI follow-ups (B124–B127) in the
packaging step or before 0.1.0 if the owner wants clean messages in the first release.

## 7. Facts found on the way (for the host)

- docling-pdf's test for the damaged case already checks the category, not upstream's `"Failed to load document
  with key "` prefix (L173 D4). The port keeps this.
- `upstream/main` `d22e071` (7.29.1) changes only `CHANGELOG.md`, `pyproject.toml` and `uv.lock` upstream. Nothing to
  port (L301).
- The probes (`probe518.py`, `probe519.py`, `probe521.py`) are local only, in a scratch folder under `/tmp`, and are
  not part of the repo.
