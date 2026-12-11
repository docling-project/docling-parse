# The engine's log levels: implementation report (L318)

## What changed

The engine logged harmless fallbacks at error level, so the plainest example printed error lines on ordinary
PDFs. Every `LOG_S(ERROR)` call in the engine has been checked: 177 calls in 37 files, all under `src/`
(`include/` has none). The default level stays `error`. Only log levels change, so the output, the behaviour and
the API stay the same.

| Result | Calls |
|---|---|
| ERROR to WARNING | 85 |
| ERROR to INFO | 13 |
| ERROR, unchanged | 70 |
| split in two: WARNING on one path, ERROR on the other | 1 (`font_cid.h:471`) |
| in a comment, not compiled, left as is | 8 |
| **total** | **177** |

## The rule used

- **ERROR stays** when an operation fails (it throws, returns a failure, a page or document fails to load), when the
  engine drops content the PDF does contain (text in a font the page lacks, with no fallback: `text.h:482`), when
  a result is wrong (a page without any `/MediaBox` keeps a zero-size box: `page_dimension.h:393`), or when an
  internal state is not expected ("should never arrive here", a tripwire, an internal misuse).
- **WARNING** when the PDF is damaged, incomplete or does not follow the spec, and the engine goes on with a
  fallback, so the output may differ from what the PDF intends. Examples: a default width, a substitute font,
  a skipped damaged operator, a skipped malformed CMap entry, the readable part of a damaged stream.
- **INFO** when the fallback gives what the PDF intends, or only a debug aid fails. Examples: the built-in data
  of a standard font has no `Ascender`, so the font box gives it (`base_font.h:245`, `:273`); a crop box larger
  than the media box is clipped to it, as the spec says (`page_dimension.h:419`); a debug dump of a font failed.

One judgment call needs a look. A character code the PDF gives no Unicode for (no `/ToUnicode`, no known
encoding) becomes WARNING (`page_font.h:856`, `:897`, `:908`, `:1196`, `glyphs.h:97`, the CMap entries in
`cmap.h` and `font_cid.h`). The page goes on, and the text keeps a visible `GLYPH<…>` marker at that spot. The
cause is the PDF, not the engine, and these lines come once per character, so a single document can print
thousands. The code had already done this for one sibling: `page_font.h:1010` ("Symbol not found in special
font") was at WARNING before this change. If the owner wants a lost character to count as an error, these
calls go back to ERROR.

### The one call that is split

`font_cid.h:471` logged "filename does not exists" before a branch. For an optional parent CMap (`usecmap`), the
function returns and keeps the file's own entries. For a required file, it throws. One call cannot have both
levels, so the log moved into the two branches: `LOG_S(WARNING)` before the `return` and `LOG_S(ERROR)` before
the `throw`. The message text and the control flow are the same as before. This adds three lines, so the later
lines of `font_cid.h` move down by 3.

## Checks

The build is in `/tmp/loglevels/build`, configured as in `cli-implementation-report.md` (Release, C API, threaded
tests, Python), with `make -j10`. The package copy is `/tmp/loglevels/pkg` (the same `pkg.sh`).

- **The 18 `tests/data/cases` PDFs, the quick start's "Read the text of every page"** (`docs/getting_started/quickstart.md`,
  with the path as its argument), at the default level:
  - before (the in-tree module of the parent commit): 6 of 18 files printed error lines, 28 lines in total:
    `case_01`, `case_02`, `case_04` and `case_08` 3 each, `case_03` 6, `case_14` 10. The lines were 12 "no
    'Ascender'", 6 "no 'Descender'", 9 "could not decode character" (`case_14`, code 1, Identity-H, no
    `/ToUnicode`) and 1 "Unknown CIDSystemInfo … Identity" (`case_14`).
  - after: **0 of 18 files print anything on stderr.** No file has a real failure.
  - the text of every page is the same before and after (compared page by page, because pages arrive in the
    order they finish). `case_14`'s text has no `GLYPH<` marker: the code-1 characters are dropped later on,
    as before.
  - The docs-round report counted 15 of 18 files with error lines. This run, on the module of the parent
    commit, found 6. The difference was not looked into; what matters is that the count after the change is 0.
- **The CLI's `page` and `render` on the same 18 files with `--log-level error`:** all exit 0, no error lines.
- **ctest** (`ctest -j6`): 17 of 17 passed. This includes the C runner and the C++ SDK runner, whose
  `log_callback` and default-level rows expect at least one ERROR record from `not_a_pdf.bin`. That load
  failure (`document.h:287`) stays ERROR.
- **pytest** `tests/test_unit_cli.py tests/test_unit_native_conformance.py -k log`: 7 passed. This includes
  `test_log_level_default_fatal`, which expects an `ERR|` line for `damaged_page.pdf`. A missing page object
  (`document.h:435`) stays ERROR.
- **Tests that check a log line's level:** none tests a level that changed, so no test was updated.
- The full suite and `uv run pre-commit run --all-files` run once at the end, after the review's fix-up. Their
  counts are in the ledger row.

## Noticed, not changed (port, not bug hunt)

- A `/Rotate` that is not a multiple of 90: the parser applies the angle as given (`page.h:1478`), but the
  renderer draws the page unrotated (`blend2d_renderer.h:2137`). Both now log WARNING. This is older code and was
  not checked further.
- Some WARNING calls are not warnings, e.g. "finished decoding content-stream!" (`stream_decoder.h:136`). That
  is out of scope here (only ERROR calls were checked). The default level `error` hides them.

## Every call

Line numbers are those before this change. In `font_cid.h`, the lines after 471 have moved down by 3.
"Throws" means the call is followed by a `throw`. The exception then fails the operator (`stream.h:628`), the
page or the load.

### `src/edit/editor.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 60 | ERROR | ERROR (unchanged) | the editor cannot open a file; returns -1 |
| 72 | ERROR | ERROR (unchanged) | the editor gets no buffer; returns -1 |
| 100 | ERROR | ERROR (unchanged) | the editor cannot open a buffer; returns -1 |

### `src/engine/docling_threaded_base.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 348 | ERROR | ERROR (unchanged) | a document fails to load |
| 356 | ERROR | ERROR (unchanged) | a document fails to load (exception) |
| 488 | ERROR | ERROR (unchanged) | a load refused while a batch runs; the load fails |

### `src/parse/enums.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 39 | ERROR | WARNING | an unknown font /Subtype; the font is treated as unknown type (as page_font.h:1475) |
| 62 | ERROR | INFO | only the name of an unknown subtype is asked for (a log or a dump); returns "NULL_ENCODING" |
| 98 | ERROR | WARNING | an unknown /Encoding name; the font goes on without that encoding |
| 118 | ERROR | INFO | only the name of an unknown encoding is asked for; returns "NULL_ENCODING" |

### `src/parse/page_item_sanitators/page_dimension.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 120 | ERROR | WARNING | an unsupported page-boundary name; falls back on the crop box |

### `src/parse/page_items/page_cell.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 401 | ERROR | ERROR (unchanged) | a cell that cannot be read back; throws |
| 458 | ERROR | ERROR (unchanged) | two cells of different reading orientation merged: an internal state that is not expected |

### `src/parse/page_items/page_cells.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 101 | ERROR | ERROR (unchanged) | cells that cannot be read back; throws |

### `src/parse/page_items/page_dimension.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 95 | ERROR | WARNING | an unsupported page-boundary name; falls back on the crop box |
| 220 | ERROR | INFO | cannot fire (the corners are sorted just above), and the PDF spec allows either corner order anyway |
| 225 | ERROR | INFO | same as :220, for the vertical corners |
| 268 | ERROR | ERROR (unchanged) | a page dimension that cannot be read back; throws |
| 393 | ERROR | ERROR (unchanged) | no /MediaBox on the page or its ancestors; the page keeps a zero-size box, so its geometry is wrong |
| 419 | ERROR | INFO | a crop box larger than the media box; it is clipped to the media box, which is what the PDF spec defines |
| 528 | ERROR | ERROR (unchanged) | no page dimensions; throws |

### `src/parse/page_items/page_image.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 346 | ERROR | ERROR (unchanged) | an image file cannot be written; throws |
| 368 | ERROR | ERROR (unchanged) | same as :346; throws |

### `src/parse/page_items/page_shape.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 288 | ERROR | ERROR (unchanged) | front() on an empty shape: an internal misuse |
| 301 | ERROR | ERROR (unchanged) | back() on an empty shape: an internal misuse |
| 314 | ERROR | ERROR (unchanged) | an index out of bounds: an internal misuse |
| 327 | ERROR | ERROR (unchanged) | x and y of different sizes: an internal state that is not expected; the shape is not transformed |

### `src/parse/page_items/page_shapes.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 83 | ERROR | ERROR (unchanged) | shapes that cannot be read back; throws |
| 130 | ERROR | ERROR (unchanged) | back() with no shapes; throws |

### `src/parse/pdf_decoders/document.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 218 | ERROR | ERROR (unchanged) | the file cannot be read; the load fails |
| 287 | ERROR | ERROR (unchanged) | qpdf cannot open the document; the load fails |
| 293 | ERROR | ERROR (unchanged) | same as :287, for another exception |
| 435 | ERROR | ERROR (unchanged) | a page object missing from a damaged file; throws, the page fails |

### `src/parse/pdf_decoders/page.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 277 | ERROR | ERROR (unchanged) | a page number out of range; throws |
| 518 | ERROR | WARNING | a page without /Resources, also not inherited; parsed with no resources |
| 1478 | ERROR | WARNING | a /Rotate that is not a multiple of 90; the angle is applied as given |

### `src/parse/pdf_decoders/stream.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 573 | ERROR | WARNING | stray operands left after a pattern's stream; ignored |
| 605 | ERROR | WARNING | a null operand (an empty array or dictionary) is dropped before the operator runs |
| 628 | ERROR | ERROR (unchanged) | an operator failed with an exception; its effect is lost |
| 633 | ERROR | ERROR (unchanged) | same as :628, for a runtime error |
| 660 | ERROR | WARNING | the graphics-state stack is empty; starts from a fresh state |
| 746 | ERROR | WARNING | Q without a matching q; the base state is kept, as other readers do |
| 2224 | ERROR | WARNING | stray operands left after a form's stream; ignored |
| 2709 | ERROR | ERROR (unchanged) | a marked-content range that runs backwards: an internal state that is not expected; its /ActualText is not applied |
| 3166 | ERROR | WARNING | Do names an XObject the resources do not define; skipped (nothing to draw) |
| 3182 | ERROR | WARNING | Do on an XObject of an unknown type; skipped |
| 3288 | ERROR | ERROR (unchanged) | a tripwire: the font keys of two states disagree, an internal state that is not expected |

### `src/parse/pdf_decoders/stream_enums.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 300 | ERROR | WARNING | an operator the parser does not support; it is ignored, as the PDF spec asks |

### `src/parse/pdf_resources/page_colorspaces.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 100 | ERROR | ERROR (unchanged) | a color space the resources do not have; throws |

### `src/parse/pdf_resources/page_font.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 412 | ERROR | ERROR (unchanged) | the resources folder is missing; the parser throws |
| 856 | ERROR | WARNING | a code with no Unicode mapping in the PDF; the text gets a GLYPH<…> marker and the page goes on |
| 897 | ERROR | WARNING | same as :856, for a CMap encoding |
| 908 | ERROR | WARNING | same as :856, for an unknown encoding; GLYPH<UNKNOWN> marker |
| 1002 | ERROR, in a comment | unchanged | inside a /* … */ block, not compiled; left as is |
| 1196 | ERROR | WARNING | a code not in the font's encoding; GLYPH<…> marker, the page goes on (the sibling at :1010 is already WARNING) |
| 1221 | ERROR | INFO | only the debug dump of the font failed; parsing is not affected |
| 1394 | ERROR | WARNING | an embedded CMap stream cannot be decoded; the font goes on without it |
| 1458 | ERROR | ERROR (unchanged) | a Type0 font with a broken /DescendantFonts; throws |
| 1475 | ERROR | WARNING | a font without /Subtype; treated as unknown type and parsing goes on |
| 1494 | ERROR | WARNING | a font without /BaseFont; the name stays "null" and parsing goes on |
| 1522 | ERROR | WARNING | a font without any name; the name stays "null" and parsing goes on |
| 1568 | ERROR | WARNING | a malformed /FontBBox; the default box is kept (the sibling "could not find font-bbox" is already WARNING) |
| 2268 | ERROR | WARNING | ascent and descent are zero; falls back on the font box |
| 2602 | ERROR | WARNING | /Widths has the wrong length; the widths present are used |
| 2611 | ERROR | WARNING | a code past the end of /Widths; it gets no width and the default is used |
| 2719 | ERROR | ERROR (unchanged) | an entry of /W of an unknown type; throws |
| 2777 | ERROR | WARNING | a /ToUnicode that is a name; ignored, as the sibling for other non-streams (already WARNING) |
| 2951 | ERROR | INFO | only the debug dump of the descendant font failed |
| 2982 | ERROR | INFO | only the debug dump of the descendant font failed |
| 2996 | ERROR | WARNING | incomplete /CIDSystemInfo; the font goes on without a predefined CMap (as "could not find cmap", already WARNING) |
| 3010 | ERROR | WARNING | a CIDSystemInfo the resources do not know; the font goes on without a predefined CMap |
| 3050 | ERROR | WARNING | same as :3010, when the CMap resource cannot be loaded |
| 3957 | ERROR | ERROR (unchanged) | a /CharProcs entry that is not a stream; throws |

### `src/parse/pdf_resources/page_font/base_font.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 150 | ERROR | WARNING | a standard font without a width for a character; the width defaults to 500 |
| 209 | ERROR | ERROR (unchanged) | a standard font without the box of a character; throws |
| 245 | ERROR | INFO | the built-in data of a standard font has no Ascender; the font's own FontBBox gives it, a sound value |
| 256 | ERROR | ERROR (unchanged) | neither Ascender nor FontBBox; throws |
| 273 | ERROR | INFO | same as :245, for the Descender |
| 284 | ERROR | ERROR (unchanged) | neither Descender nor FontBBox; throws |
| 329 | ERROR | ERROR (unchanged) | no FontBBox; throws |

### `src/parse/pdf_resources/page_font/base_fonts.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 155 | ERROR | WARNING | a font name that matches no standard font; the "Unknown" substitute font is used |
| 308 | ERROR | ERROR (unchanged) | a font resource file without a FontName; throws |

### `src/parse/pdf_resources/page_font/cmap.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 289 | ERROR | ERROR (unchanged) | a CMap target that is not a string; throws |
| 323 | ERROR | WARNING | a malformed UTF-16 target in a CMap; that entry becomes a GLYPH<cmap:…> marker and parsing goes on |
| 329 | ERROR | WARNING | same as :323, for a UTF-8 error |
| 353 | ERROR | WARNING | same as :323, for an invalid code point |
| 360 | ERROR | WARNING | same as :323, for a UTF-8 error |
| 421 | ERROR | WARNING | a range entry outside the codespace; that code is skipped (the identity sibling is already WARNING) |
| 497 | ERROR | ERROR (unchanged) | a CMap operator with too few operands; throws |
| 519 | ERROR | ERROR (unchanged) | a CMap operator with too few operands; throws |
| 549 | ERROR | WARNING | beginbfrange without a count; the count defaults to 0 and parsing goes on |
| 597 | ERROR | WARNING | an empty endbfrange; skipped |
| 606 | ERROR | ERROR (unchanged) | endbfrange with fewer operands than its count; throws |
| 619 | ERROR, in a comment | unchanged | a // comment, not compiled; left as is |
| 629 | ERROR, in a comment | unchanged | a // comment, not compiled; left as is |
| 674 | ERROR | WARNING | a bfrange target of an unknown type; that range is skipped |
| 686 | ERROR | WARNING | a mapping outside the codespace; kept as the PDF gives it |
| 691 | ERROR | WARNING | a code mapped twice; the later mapping wins |
| 757 | ERROR | WARNING | invalid UTF-8 in a range target; the rest of that target is dropped |
| 809 | ERROR | WARNING | a range longer than its target array; the rest of the range is skipped |
| 830 | ERROR | WARNING | beginbfchar without a count; the previous count is kept and parsing goes on |
| 850 | ERROR | WARNING | endbfchar with fewer entries than its count; the missing ones are skipped |

### `src/parse/pdf_resources/page_font/font_cid.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 248 | ERROR | WARNING | a malformed codespace range in a CMap; that entry is ignored |
| 273 | ERROR | WARNING | a malformed CID range in a CMap; that entry is ignored |
| 293 | ERROR | WARNING | a malformed CID char in a CMap; that entry is ignored |
| 471 | ERROR | ERROR / WARNING | a CMap resource file is missing: split in two calls, WARNING for a missing usecmap parent (not required: its entries are skipped and the file's own are kept), ERROR when the file is required (throws) |
| 516 | ERROR | ERROR (unchanged) | a resource file is missing; throws |
| 559 | ERROR | WARNING | a line of a CID table with fewer columns; that column is skipped for the CID |
| 610 | ERROR | WARNING | a CID table entry that is not a code point; the CID gets a GLYPH<cid:…> marker |
| 617 | ERROR | ERROR (unchanged) | unreachable (the two branches before it cover every case); left as is |
| 655 | ERROR, in a comment | unchanged | a // comment, not compiled; left as is |
| 676 | ERROR, in a comment | unchanged | a // comment, not compiled; left as is |

### `src/parse/pdf_resources/page_font/glyphs.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 97 | ERROR | WARNING | a glyph name the glyph lists do not know; the text gets a glyph[name] marker |
| 156 | ERROR | ERROR (unchanged) | a resource file is missing; throws |
| 208 | ERROR | WARNING | a glyph name defined twice in a glyph list; the first one is kept |
| 212 | ERROR | WARNING | a glyph-list value that is not a code point; the name gets a glyph[…] marker |
| 218 | ERROR | WARNING | a glyph-list line that cannot be read; ignored |
| 251 | ERROR | ERROR (unchanged) | a resource file is missing; throws |
| 285 | ERROR | WARNING | a glyph name defined twice in a glyph list; the first one is kept |

### `src/parse/pdf_resources/page_grphs.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 116 | ERROR | ERROR (unchanged) | a graphics state the resources do not have; throws |

### `src/parse/pdf_resources/page_xobject_form.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 284 | ERROR | ERROR (unchanged) | a form /Matrix of the wrong length; throws |
| 333 | ERROR | ERROR (unchanged) | a form /BBox of the wrong length; throws |
| 348 | ERROR | WARNING | a /BBox entry that is not a number; the default is kept |
| 362 | ERROR | WARNING | a form without its required /BBox; the default box is kept |

### `src/parse/pdf_resources/page_xobject_image.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 1143 | ERROR | WARNING | the raw data of an image stream cannot be read; goes on without it (the sibling for the decoded data is already WARNING) |
| 1883 | ERROR | ERROR (unchanged) | an image file cannot be written; throws |
| 1899 | ERROR | ERROR (unchanged) | an image file cannot be read; throws |

### `src/parse/pdf_resources/page_xobjects.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 230 | ERROR | WARNING | a name the resources do not define; the caller skips it (nothing to draw) |
| 245 | ERROR | ERROR (unchanged) | a lookup of an image that is not there; throws |
| 260 | ERROR | ERROR (unchanged) | a lookup of a form that is not there; throws |
| 275 | ERROR | ERROR (unchanged) | a lookup of a PostScript XObject that is not there; throws |
| 285 | ERROR | WARNING | an XObject that is not a stream; marked unknown and skipped |
| 316 | ERROR | WARNING | an XObject with an unknown /Subtype; marked unknown and skipped |
| 367 | ERROR | INFO | the same key loaded again; keys of one dictionary are unique, so it is the same entry |
| 388 | ERROR, in a comment | unchanged | a // comment, not compiled; left as is |
| 402 | ERROR | INFO | same as :367, for a form |
| 428 | ERROR | INFO | same as :367, for a PostScript XObject |
| 453 | ERROR | WARNING | an XObject of an unknown type; skipped |

### `src/parse/pdf_states/global.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 153 | ERROR | WARNING | a state operator with extra operands; the expected ones are used |
| 156 | ERROR | WARNING | second line of the :153 message |
| 161 | ERROR | WARNING | a state operator with too few operands; skipped, as text.h:269 |

### `src/parse/pdf_states/grph.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 489 | ERROR | WARNING | a graphics operator with too few operands (a damaged stream); skipped, as text.h:269 |
| 632 | ERROR, in a comment | unchanged | a // comment, not compiled; left as is |
| 661 | ERROR | WARNING | a dash array of the wrong type; defaults to an empty array (solid line) |
| 676 | ERROR | WARNING | a dash phase of the wrong type; defaults to 0 |
| 697 | ERROR | WARNING | a flatness of the wrong type; defaults to 0 |

### `src/parse/pdf_states/shape.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 813 | ERROR | WARNING | a path operator with extra operands; the expected ones are used |
| 816 | ERROR | WARNING | second line of the :813 message |
| 825 | ERROR | WARNING | a path operator with too few operands (a damaged stream); skipped, as text.h:269 |

### `src/parse/pdf_states/text.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 257 | ERROR | WARNING | a text operator with extra operands; the expected ones are used and parsing goes on |
| 260 | ERROR | WARNING | second line of the :257 message |
| 269 | ERROR | WARNING | a text operator with too few operands (a damaged stream); the operator is skipped, as other readers do |
| 352 | ERROR | WARNING | Tf with operands of the wrong type; the current font is kept |
| 365 | ERROR | WARNING | Tf names a font the page does not have; falls back on the previous font (if there is none, :482 logs the loss at ERROR) |
| 409 | ERROR | WARNING | Tj with a number instead of a string (a damaged stream); nothing to show, the operator is skipped |
| 460 | ERROR | WARNING | a TJ item that is neither a string nor a number; the item is skipped |
| 482 | ERROR | ERROR (unchanged) | text in a font the page does not have and with no fallback; the text is dropped |
| 485 | ERROR | ERROR (unchanged) | the font keys that belong to the :482 message |
| 487 | ERROR | ERROR (unchanged) | last line of the :482 message |
| 1234 | ERROR | WARNING | a 2-byte string with an odd byte at the end; the last byte is dropped (the sibling "non-even values" is already WARNING) |
| 1369 | ERROR | ERROR (unchanged) | "should never arrive here": an internal state that is not expected |

### `src/parse/qpdf/stream_decoder.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 119 | ERROR | WARNING | a damaged content stream; the operators read before the damage are kept and a recovery follows (its "keeping … bytes" line is already WARNING) |
| 165 | ERROR | WARNING | same as :119, for one stream of a /Contents array; the others are still read |
| 222 | ERROR | WARNING | the recovered prefix of a damaged stream also stops early; what was read is kept |

### `src/parse/qpdf/stream_instruction.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 95 | ERROR | ERROR (unchanged) | an operand read as an integer is not one; throws (stream.h:628 then skips the operator) |
| 107 | ERROR | ERROR (unchanged) | an operand read as a number is not one; throws, as :95 |
| 126 | ERROR | ERROR (unchanged) | an operand read as a string is not one; throws, as :95 |
| 149 | ERROR | ERROR (unchanged) | same as :126; throws |

### `src/parse/qpdf/to_json.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 228 | ERROR, in a comment | unchanged | inside a /* … */ block, not compiled; left as is |

### `src/parse/utils/files.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 80 | ERROR | ERROR (unchanged) | a folder that does not exist; the listing fails |
| 130 | ERROR | ERROR (unchanged) | a folder that cannot be read; the listing fails |

### `src/parse/utils/jpeg/jpeg_utils.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 450 | ERROR | ERROR (unchanged) | a JPEG output file cannot be opened; the write fails |
| 745 | ERROR | ERROR (unchanged) | same as :450 |

### `src/parse/utils/timer.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 100 | ERROR | ERROR (unchanged) | an unknown time unit: an internal misuse; returns 0 |

### `src/render/blend2d_renderer.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 2137 | ERROR | WARNING | a /Rotate that is not a multiple of 90; the page is rendered unrotated |
| 4386 | ERROR | ERROR (unchanged) | path segments and points disagree: an internal state that is not expected; the subpath is cut short |

### `src/resources.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 49 | ERROR | ERROR (unchanged) | the resources folder does not exist; every font lookup after it fails |
