# Step 5a.1 implementation report: the docling-core-free groundtruth record, alongside

Inputs: `LEDGER.md` L136–L145 (L139 the user's fidelity directive), L40, L42, L60, L70, L62 (f), L63 (2), L38;
`review/step5a-scoping.md` (§1.3–§1.4, §2.1–§2.8, §3, §5), amended by L140, L141, L143, L144 (superseded by L147); the 4f fix-up and
4f.7 reports (commands). Line numbers below are at `06900de` unless stated.

## 1. Verdict

`tests/groundtruth_page.py` holds the format-1 page record, its writer from the public `Page`, the reader, a
line-for-line port of the old comparator, the reviewed-exception table (only `QPDF11_EXTRA_HYPERLINK`), the converter
from the old `.py.json.gz` dicts and the legacy-page adapter. It imports no `docling_core`, directly or at run time
(checked: importing it loads no `docling_core` module). Nothing reads it yet. The only change to existing code is
moving `_round_floats` into `groundtruth_io.py`, and both old import paths still work. No existing test changes
behaviour. Nothing under `src/`, `include/`, `rust/`, `docling_pdf/`, `tests/c`, `tests/cpp`, `tests/conformance`,
`pyproject.toml` or `CHANGELOG.md` was touched. The converter, the corpus and the equivalence harness did not run (5a.2).

**Amendment (L147, after the user answered Q43 = §6 U1):** the embedded bitmap data is dropped from the format
(option (d), superseding L144). The converter drops bitmap `mode`/`image`; everything compared is unchanged. Commit
`test(5a.1): drop the embedded bitmap data from the record (L147)`, after `b463339`.

## 2. Commits (`a030847..HEAD`, all as the configured user, with sign-off)

| Commit | Checkpoint | Tests run |
|---|---|---|
| `a030847` | `_round_floats` moved into `groundtruth_io.py`; `rendering_regression.py` imports it from there; `test_regression_parse.py` imports it from there too, so `tests.test_regression_parse._round_floats` still resolves | `test_unit_bitmap_artifacts.py` (uses it through `page_bitmap_groundtruth`) 4 passed; `pytest --collect-only tests` 2398 collected; ruff clean |
| `28de97e` | `tests/groundtruth_page.py`, `tests/test_unit_groundtruth_page.py` | the new tests, 86 passed; ruff, ruff format, mypy clean |
| `cc14174` | this report | — |
| (amendment) | L147: `images.mode`/`images.image` dropped from the converter and the format; tests and this report adjusted | the new tests, 87 passed; pre-commit on the two changed files clean |

End of step: the new tests plus the 27 files that import `groundtruth_io` / `rendering_regression`, and pre-commit (§9).

Files: `tests/groundtruth_io.py` (+11), `tests/rendering_regression.py` (±1), `tests/test_regression_parse.py`
(−10, +1 import), `tests/groundtruth_page.py` (new, 609 lines after `ruff format`), `tests/test_unit_groundtruth_page.py`
(new, 388).

## 3. The format as built

```text
{"format": 1,
 "crop": [x0, y0, x1, y1],                        # the old dimension.crop_bbox l, b, r, t: the eps basis
 "char_cells" | "word_cells" | "line_cells":
     {"r_x0" .. "r_y3", "text", "font_key", "font_name", "widget"},          # columns of lists
 "shapes": {"x": [[...]], "y": [[...]], "has_graphics_state", "line_width", "miter_limit", "line_cap",
            "line_join", "dash_phase", "dash_array": [[...]], "flatness",
            "rgb_stroking_r/g/b", "rgb_filling_r/g/b"},
 "images": {"x0", "y0", "x1", "y1"},             # visible rows only, the visible box when it has one
 "widgets": {"x0" .. "y1", "text", "description", "field_name", "field_type", "field_flags", "appearance_state"},
 "hyperlinks": {"x0" .. "y1", "uri"}}
```

Written through `groundtruth_io.dump_groundtruth_json` (compact gzip under `DOCLING_PDF_GT_FORMAT=gz`). Floats
rounded to 3 digits by `write_page_record`, as `save_as_json_rounded` does today. Converted values are already rounded
and pass through unchanged.

How it differs from scoping §2.1:

1. **The embedded bitmap data is dropped** (`BitmapResource.mode` and `.image`, the base64 PNG data URI with its
   `mimetype`, `dpi` and `size`), as the scoping proposed (F7). The first 5a.1 commit kept it under L144; L147
   (Q43, §6 U1) reversed that. The converter documents the drop with its other dropped fields (module docstring).
   **Size:** with the data gone, the scoping's estimate holds again: about 36 % of today's `.py.json.gz`, ~150 MB
   for the 1,021 pages instead of 413 MB (scoping §2.1, a 40-file sample; 5a.2 measures it).
2. **Link uris are stored normalised**, as the old files hold them. `write_page_record` normalises a written uri the
   way the old model did, and the comparator normalises the predicted uri before the exact comparison (L141; the
   scoping proposed comparing raw).
3. **The dropped placeholders are checked (L140)**: cell `rgba` equals docling-core's default `{0, 0, 0, 255}`, `orig`
   equals `text`, every `index` equals the row's position, and shape `parent_id` is 0. A file that breaks any of these
   is refused and listed.
4. **The scoping's textline-export reproduction** (its §2.1, last sentence) is not in 5a.1. The `.char/.word/.line.txt`
   files stay as they are, and no code here writes them (§7).
5. **No file-name suffix helper.** The scoping's `.page.json.gz` beside `.py.json.gz` (b2) assumed the shared dataset.
   Under L138 the files go to a new dataset, so 5a.2 picks the name. The comparator needs only the `<doc>.page_no_<n>.`
   prefix (the qpdf 11 rule reads the document name from it).

The old files' other keys are dropped without a check because nothing compares them today (scoping §1.4): the other
`dimension` boxes, `angle` and `boundary_type`; `has_chars`, `has_words` and `has_lines`; cell `text_direction`,
`confidence`, `from_ocr`, `rendering_mode` and the rects' `coord_origin`; shape `coord_origin` and the alpha of
`rgb_stroking`/`rgb_filling`; the bitmap `mode` and `image` (L147). `lines` is always empty and must stay empty (H5).
A page-level `image` or a bitmap `uri` is still refused as an unseen key (H3). Neither occurs in the corpus. The bitmap
`uri` is docling-core's deprecated predecessor of `image` ("Use 'image' field instead"), but nothing shows that a file
holding it holds the same data as `image`, so it is not dropped. The page-level `image` is a page image, not the
bitmaps' data.

## 4. The pieces

- **Writer** `record_from_page(page)` reads a `docling_pdf._native.Page` decoded as the regression decodes it
  (`PageRequest.…(keep_glyphs=True)`, default crop boundary). It keeps values unrounded and the uri raw, as a page
  under test. `widget` and `has_graphics_state` become `bool`, so a written file says `true`/`false` as today.
  `write_page_record(path, record)` rounds and normalises.
- **Reader** `load_page_record(path)` refuses any `format` other than 1.
- **Comparator** `verify_page(true, pred, filename) -> [(part, message)]`, a port of `test_regression_parse.py:162-614`
  (`:172-624` before `a030847`):
  - eps = `max((x1 − x0)/100, |y1 − y0|/100)` of the **truth's** crop (`BoundingBox.width` is `r − l`, `height`
    is `abs(t − b)`), and every `< eps` is strict;
  - the same counts (rows, shape points, dashes);
  - `normalize_text` on `text`;
  - exact equality for `font_key`, `font_name`, `widget`, `has_graphics_state`, `line_cap`, `line_join`, the rgb
    channels, the widget strings and `field_flags`;
  - the old assertion messages;
  - `_describe_cell_count_mismatch` and its delta file, under the same directory;
  - parts: one per cell kind, plus `"tables"` for the first failure among bitmaps, shapes, widgets and links,
    compared once per page (b4).

  Bitmap, widget and link boxes compare `x0, y0, x1, y1`. The old four-point polygon holds each of these twice, and
  the converter checks the axis rectangle, so the verdict is the same.
- **URI (L141)** `normalize_uri(u)` is `str(pydantic.AnyUrl(u))`, or `u` where that raises. That is the "before"
  validator of docling-core 2.103.1's `PdfHyperlink.uri` field (`AnyUrl | str | None`, `page.py:405-424`), which calls
  `AnyUrl(v)` directly. pydantic 2.14.1 is installed and imported directly.
- **Exceptions** `QPDF11_EXTRA_HYPERLINK` and `_expected_qpdf11_hyperlinks`: copied with the same behaviour. They
  are still strict, and the old copy stays live until 5a.3. The extra uris go through `normalize_uri`, because a
  native uri is raw while the old side compared the model's `str(uri)`.
- **Converter** `convert_page(old) -> (record, mapped)` is a pure transform. It returns the count of absent strings
  mapped to `""` per field (L143 (3)). It raises `ConversionError(problems)` that lists **every** problem in the
  file: the L140 placeholders, a bitmap/widget/link polygon that is not an axis rectangle, unknown keys (H3), an
  explicit `""` where the old files mean "absent" (H4), non-empty `lines`, and a missing key or wrong type.
- **Legacy adapter** `record_from_legacy_page(page)` = `convert_page(page.model_dump(by_alias=True, exclude_none=True))`
  (H1). It imports nothing from docling-core.

## 5. Host decisions taken (the user may override)

| # | Decision | Reason |
|---|---|---|
| H1 | The legacy adapter reads the page through pydantic's Python-mode `model_dump` and the converter, not field by field | One code path for truth and the legacy prediction. The L140 placeholder checks and the axis-rectangle check then also hold on the legacy side, every page. The old comparator compared `index`, `rgba` and `orig` on both sides, and this shows that those comparisons would pass there. Python mode keeps floats (NaN included) exactly as the attributes hold them, unlike JSON mode. Cost on the largest truth page (31,821 shapes): 0.76 s, against 1.30 s for `get_page()` itself |
| H2 | ~~`mode` is kept with `image` as "the image data"~~ Superseded by L147: both are dropped | — |
| H3 | Every key of an old row must be one the corpus holds (the survey, §8 F2), otherwise the file is refused | The conversion may drop only fields it documents. A key not seen so far, such as a page-level `image` or a bitmap's deprecated `uri` (both image data), goes to the user instead of disappearing silently (L139, L143 (2)) |
| H4 | An explicit `""` in a widget string or a link uri is refused | The old files omit an absent string, and the legacy builder turns `""` into None. Mapping absent to `""` is a shape change only if `""` never appears by itself. Otherwise one old value would change its verdict (truth `""` against prediction None failed before) |
| H5 | Non-empty `lines` is refused | It is not compared, but dropping it would lose data. It is empty in all 1,021 files |
| H6 | ~~The writer leaves `images.mode`/`images.image` out~~ Moot under L147: the format has no such columns, so the writer and the converter produce the same columns | — |
| H7 | The truth uri is compared unchanged and only the prediction is normalised | L141 ("against the stored normalised truth (unchanged)"). The old comparator also normalised the truth. A probe shows that the two give the same result (§8 F3) |
| H8 | `verify_page` reports per cell kind plus one `"tables"` part | Scoping b4. The page verdict is the same as before (§8 F4). 5a.3 maps the parts onto the results table |
| H9 | The old `verify_cells` silent `return False` for a non-`PdfTextCell` is not ported (scoping F2) | The record always has the cell fields. An old row without `font_key` is refused as a missing key |
| H10 | The asserts stay asserts, as in the old comparator | A line-for-line port. The helper module is not rewritten by pytest, so messages lack pytest's value dump. That affects diagnostics only, and the messages themselves are kept |

## 6. For the user to decide

**U1 — resolved: Q43, L147 (option (d), the data is dropped; supersedes L144).** Kept below as asked and answered.

**U1 — the embedded bitmap data when truth is re-written from the public API (item 2 of the brief).**

- *What the old writer stored:* for each visible bitmap, the legacy builder decoded the image to pixels (JPEG through
  PIL; "raw" and "jbig2" through `PIL.Image.frombytes` with the legacy `get_pil_mode()`), converted it to RGBA, and
  stored docling-core's `ImageRef.from_pil(…)` result: a PNG data URI plus `dpi`, `size` and `mimetype`
  (`docling_pdf/pdf_parser.py:772-806`). 8,257 of the corpus's 9,272 truth bitmaps carry one (`mode: embedded`); the
  other 1,015 are placeholders.
- *What the native API gives:* `Page.encoded_images()` (with `keep_image_bytes=True`) returns each placement's
  **encoded** bytes, format, colour model, size and bits per component (spec §9). It returns no decoded pixels, and
  no PNG. Spec §9 says that about 9 % of the corpus's placements give no usable image from these bytes (every JBIG2
  and CCITT image, Flate images with bits per component ≠ 8 or `/Indexed`, a few unreadable JPEGs). Decoded pixels per
  placement are post-v1 (B35).
- *So:* as it stands, the native API **cannot** produce today's `image` value. Test code could rebuild it for part of
  the placements: decode JPEG and 8-bit RAW with PIL, mirror the legacy mode mapping, and PNG-encode and base64 it as
  `ImageRef.from_pil` does. Whether the result is byte-identical to today's data URIs is not established (it depends
  on the PIL/zlib PNG encoder, among other things). The other ~9 % cannot be rebuilt at all.
- *How the writer handles it now:* `record_from_page` has no `mode`/`image` columns, so a page re-written under
  `--update-groundtruth` after 5a.3 would lose them. Converted files keep them. Nothing compares them either way.
- *Options:*
  - (a) accept that re-written pages carry no bitmap data. Simplest, but a refresh deletes data that L144 keeps;
  - (b) the writer copies `mode`/`image` from the existing truth file of that page when re-writing, as long as the
    visible image count is unchanged. That keeps the data, but it may no longer describe the page;
  - (c) rebuild the data in test code from `encoded_images()` as described above. Partial, not proven
    byte-identical, more test code (L63);
  - (d) drop the bitmap data from the format after all. This would reverse L144.

  Answered: (d), Q43 → L147.

No other user decision is open. No new reviewed exception was found (none was looked for: that is 5a.2).

## 7. What 5a.2 needs from this module (and what is left)

- `convert_page(old_dict)` per truth file (all 1,021, L143 (1)). Collect `ConversionError.problems` per file for the
  refusal list. Sum `mapped` for the record of the `""` mapping. Write a converted record with
  `dump_groundtruth_json` directly. `write_page_record` would round again and normalise again: both are idempotent on
  the probes (§8 F3) but not needed for a pure transform.
- For the harness (scoping §2.5): `record_from_page(native page)`, `record_from_legacy_page(legacy page)`,
  `verify_page(...)`; `load_page_record` once files exist. For item 4 ("writer equals converter"), compare
  `_round_floats(record_from_page(p))` with its uris normalised against the converted record. The unit test does exactly this on two committed fixtures.
- **Not built yet, needed by 5a.2 item 4 / 5a.3:**
  - the textline exports from public fields, `({r_x0:06.02f}, {r_y0:06.02f}) … {font_key:>10} {text}`, joined by
    `"\t<|special_separator|>\n"`;
  - the new file names;
  - the mapping of `verify_page`'s parts onto the old results table;
  - the missing-reference rule (L62 (f)).
- The perturbation sample (scoping §2.5 item 5) can reuse the unit tests' mutation tables (`TOLERANT`, `EXACT`,
  `REFUSALS` in `tests/test_unit_groundtruth_page.py`).

## 8. Findings (L42 classification)

| # | Finding | Class | Action |
|---|---|---|---|
| F1 | The old files never hold `null`: pydantic's `exclude_none` omits the key. "Absent" is a missing key (437 links without a uri; widget `text` absent in 229 of 292, `description` in 75, `appearance_state` in 275). The scoping and L143 say `null` | pre-existing; wording | the converter treats a missing key and `null` alike, then maps to `""` and counts it |
| F2 | Survey of all 1,021 truth files (reading the keys only, no conversion): one page key set; one key set each for cells (2,817,381 rows), shapes (329,710) and links (897); bitmaps with or without `image`; widgets with 8 combinations of optional keys. `crop_box` everywhere; `angle` is 360 on 5 pages (not compared); every rect is `BOTTOMLEFT` | data input | `OLD_KEYS` (H3) is exactly this set |
| F3 | URI probe (`/tmp/step5a1/probe_uri.py`, imports docling-core, outside the repo): all 460 truth uris are fixed points of `normalize_uri`; `normalize_uri` equals docling-core's `str(PdfHyperlink(uri=…).uri)` on every one; on the pages that have links, all 897 native raw uris normalise to their truth value; docling-core differs only on `""` (its `None` → `"None"` on both sides, against `""` here, same verdict) | design input | H7; the 5a.2 corpus run is the proof |
| F4 | The old main test compared the non-cell tables once per cell kind and, within a kind, stopped at the first failure, so a bitmap failure hid that kind's cell checks. The new comparator always checks every kind and reports the tables once. The set of failing pages is the same; per-kind messages can differ | pre-existing (scoping F4) | none; 5a.2's per-table verdict comparison should match `"tables"` against the old per-unit table failures |
| F5 | On both committed fixtures (`tests/conformance/content.pdf`, 3 pages with cells, a shape, 2 images, a widget and a link; `slice.pdf`, with a `/Rotate 90` page), the native writer's record equals the legacy adapter's value for value (uris normalised), under `keep_glyphs=True`. That is a two-file sample of scoping risk 1, not the corpus | evidence | the corpus check is 5a.2 |
| F6 | The venv's assets still point to a deleted build folder (scoping F6) | environment | runs used `DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources` |

Nothing introduced. No backlog entry proposed.

## 9. Verification (L40)

| Command | Result |
|---|---|
| `DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources uv run --no-sync pytest tests/test_unit_groundtruth_page.py` | **86 passed** (0.5 s); after the L147 amendment **87 passed** (one more refusal case: a bitmap `uri`) |
| Bite checks (temporary edits to the module, restored): no uri normalisation; cell eps loosened to `<= 1.02 eps`; `normalize_text` off; `orig` check off; eps from the prediction's crop | 4 / 10 / 1 / 2 / 29 tests fail respectively |
| `git grep --untracked -n docling_core -- tests/groundtruth_page.py tests/test_unit_groundtruth_page.py` | no match; `import tests.groundtruth_page` loads no `docling_core` module |
| End of 5a.1: the new tests plus every test file that imports `groundtruth_io`, `rendering_regression` or `groundtruth_page` (27 files, the three parse/render regressions included) and `test_regression_native_parity.py` (imports `test_regression_parse`; opt-in, skips) | **321 passed, 6 skipped**, 19 min 30 s, exit 0 (run with `-q`, so the skip reasons were not listed; the opt-in native parity test is one of them) |
| `uv run --no-sync pre-commit run --all-files` | all passed (ruff format, ruff, mypy, uv-lock, locale hook) |

Not run (L40, the brief): the full suite (5a.3), the converter on the corpus, the equivalence harness, Windows VM,
RHEL, sanitizers, load loops.
