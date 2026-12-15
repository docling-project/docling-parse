# Step 4b external review: validation

Review: `review/step4b-external-review-codex.md` (Codex, REQUEST CHANGES, 3 findings) of `26e8284..b99804f`.
Validated at `6ce54a9` against the code, not the reports. Probes ran from `/tmp/step4b-val/` against the
in-tree Python extension (`docling_pdf/_native.cpython-315-darwin.so`, built in 4b.3/4b.4); nothing in the repo
was changed except this file.

| # | Finding | Classification | Origin | L42 | Action |
|---|---|---|---|---|---|
| 1 | `renderable` with all three cell switches off renders no text | **LEGITIMATE** | introduced by **4b.2** (the API boundary); the decoder coupling is upstream (docling-parse #208) | (a) introduced, silent wrong output | **fix now** |
| 2 | spec §6.1 says parse-only pages decode no image samples; inline images still do | **LEGITIMATE-MINOR** | the sentence: **4b.2**; the inline path: upstream (#323), works as its flag's contract says | sentence: (a); code: none of (a)–(c) | **fix the sentence now; B34** |
| 3 | the size is documented as the crop box; it is the `page_boundary` box | **LEGITIMATE-MINOR** | **4b.1** wording, made wrong by **4b.2** (`page_boundary`), repeated by **4b.4** (Rust) | (a) introduced (docs) | **fix now** (docs only) |

Nothing in the review is wrong or noise. The review's side remark that finding 2's parse-only TSV rows "cannot
establish the allocation guarantee" is true but asks for nothing: memory is not API behaviour a TSV verb can check
(L63 rule 1), and the fix below narrows the claim instead.

## Finding 1: renderable with every cell switch off

**Code.** `src/capi/docling_pdf.cpp:892` refuses `renderable` unless `keep_shapes and keep_bitmaps`; it does not
look at the cell switches. `src/parse/pdf_states/text.h:622-628` (`add_cell`, upstream since #208) returns before
building the cell, and the text render instruction is built in the same function, when none of `keep_char_cells`,
`create_word_cells`, `create_line_cells` is on. 4b.2 commit `0d6415b` made the three switches per-request options,
so the combination is reachable through the new API; neither file in the decoder changed in 4b.

**Reproduced** (`slice.pdf` page 1, `render(1.0)`, pixels with red < 128, all 8 combinations):

| chars, words, lines | result |
|---|---|
| 1 1 1, 1 1 0, 1 0 1, 1 0 0, 0 1 1, 0 1 0, 0 0 1 | renderable, 20,757 dark pixels each |
| 0 0 0 | renderable, **20,600** dark pixels (the 157 of the text are gone, as the review says) |

So the rule needed is exactly "at least one of the three is on". With only some switches off the render is
pixel-identical, because any one switch makes `add_cell` build the instruction; rejecting more would refuse
requests that work.

**Is rejection right?** Yes. It is the rule L69 (`keep_shapes`) and L74 D2 (`keep_bitmaps`) already chose for
content a render draws, it needs no decoder change (L70's principle), and the request fails loudly instead of
silently. The alternative, forcing char building on for renderable requests and hiding the tables, changes what
the user asked to skip, needs the user's choice tracked separately for `MISSING_CONTENT`, and adds work; it is
not smaller.

**Smallest fix (4b.2 code).**
- `src/capi/docling_pdf.cpp:892`: add `and (q.config.keep_char_cells or q.config.create_word_cells or
  q.config.create_line_cells)` to the condition; message "a renderable request keeps shapes, bitmaps and at
  least one cell table". C++, Python and Rust go through this check; no binding changes.
- Docs: spec §6.1 `dpdf_request_set_renderable` errors and the decode-options rows of the three switches ("all
  three off refuses `renderable`, a render draws the text through them"), spec §10 `select_error` row (line 595),
  `include/docling_pdf.hpp:921` comment, `include/docling_pdf.h` comments of the three setters (as the
  `keep_shapes`/`keep_bitmaps` ones say "false refuses renderable").
- TSV: **row 233** (`intersects keep_char_cells=0 create_word_cells=0 create_line_cells=0 …`) runs renderable in
  the runners (comment at line 196: "the runners' documents are renderable otherwise"), so it would turn into a
  selection error; add `renderable=0` to it and extend that comment to the cell switches. Add one row:
  `content.pdf	select_error	keep_char_cells=0 create_word_cells=0 create_line_cells=0 renderable=1 all	invalid_argument	-`.
- Verification (L40): rebuild both build dirs; C and C++ conformance, `tests/test_unit_native_conformance.py`,
  `cargo test` on 1.100.1 and 1.75.0, ctest both builds, pre-commit; the new row fails with the check removed.

## Finding 2: inline images on parse-only pages

**Code.** b8 (`src/capi/docling_pdf.cpp:912`) sets the existing `extract_bitmap_pixels` to `renderable`. That flag
is read only in `src/parse/pdf_decoders/page.h:603` for image XObjects, and its own contract
(`src/parse/config.h:58-64`) is "the pixel payload of image XObjects". The inline path
(`src/parse/pdf_states/bitmap.h:478-502`, upstream #323, unchanged in 4b) always undoes the transport filters and,
when the chain is only transport filters, keeps the result as `decoded_stream_data` on the page.

**Reproduced** (a 3000 × 3000 RGB FlateDecode image, 27 MB decoded, the same page once as an inline image and once
as an XObject; peak RSS of one process that parses the page and holds it):

| | parse-only | renderable |
|---|---|---|
| XObject | 22 MB | 106 MB |
| inline image | **106 MB** | 106 MB |

So the spec's "a parse-only page decodes no image samples (b8)" (`docs/api/spec.md:356`) is true for XObjects only.

**Fix now: the sentence, not the code.** The code does what its flag documents, nothing in the API returns wrong
data, and inline images in ordinary documents are small (ISO 32000 recommends them only for small images), so
none of L42 (a)–(c) applies to the code; making the inline path honour the flag changes upstream decoder code
that 4b does not need (L70). Replace the sentence with: "a parse-only page does not defilter the samples of image
XObjects (b8); inline images, which come inside the content stream, are still defiltered (B34)".

**Backlog B34** (next ID): "Inline images are defiltered and their samples kept on parse-only pages:
`pdf_states/bitmap.h:478-502` ignores `extract_bitmap_pixels`, which `config.h` scopes to XObjects. A 3000 × 3000
FlateDecode inline image holds the same 106 MB peak parse-only as renderable (XObject: 22 MB). Upstream (#323);
memory and time only, no output change. Gate the defilter on the flag post-v1, or in 4c if `keep_image_bytes`
touches this path. `review/step4b-external-review-validation.md`."

## Finding 3: the size under `page_boundary=media`

**Code.** `dpdf_page_size` (`src/capi/docling_pdf.cpp:1065-1072`) returns the extent of the page dimension's
`bbox`, which is the cell frame and follows `page_boundary`. The text "the crop box after /Rotate" is in
`include/docling_pdf.h:254`, `docs/api/spec.md:427` and `rust/docling-pdf/src/page.rs:37`. The Python stub, the
pybind11 docstring, the C++ header and spec §10 say only "the cell frame's size", which is right.

**Reproduced** (`content.pdf` page 2): `page_boundary=crop` gives size 590 × 760; `page_boundary=media` gives
612 × 792 while `crop` stays `10 20 600 780` (the TSV `geometry … page_boundary=media 2 size` row requires 612 792).
The behaviour is right; the three sentences are wrong.

**Fix (docs only).** In the three places: "the cell frame's size: the `page_boundary` box (the crop box by
default) after `/Rotate`".

## Not in the review

Nothing new found; I did not look beyond the three findings. One consequence the review did not state is the
row 233 change under finding 1: the review's fix alone would break an existing row in all four runners.

## Decisions

None needs the user: finding 1 follows the L69/L74 D2 precedent, findings 2 and 3 are wording corrections, and B34
is a backlog entry under L42. The host records the fix-up (all three now, B34 to the backlog).
