# The engine's log levels: implementation report (L318)

## What changed

The engine logged harmless fallbacks at error level, so the plainest example printed error lines on ordinary
PDFs. Every `LOG_S(ERROR)` in the engine has been checked. `git grep` finds 177 of them in 37 files, all under
`src/` (`include/` has none). 10 of the 177 are inside comments, which leaves 167 live calls. The default level
stays `error`. Only log levels change, so the output, the behaviour and the API stay the same.

The change landed in three commits: `b144ab8`, the fix-up after the review (`0722a0c`), and the fix-up after
the fix-up check (see "The review and the fix-up" below). Together they give:

| Result | Calls |
|---|---|
| ERROR to WARNING | 41 |
| ERROR to INFO | 12 |
| ERROR, unchanged | 113 |
| split in two: WARNING when the font-box fallback gives a height, ERROR when it does not (`page_font.h:2268`) | 1 |
| in a comment, not compiled, left as is | 10 |
| **total** | **177** |

## The rule used

- **ERROR stays** in these cases:
  - an operation fails: it throws, it returns a failure, or a page or document fails to load;
  - content is lost or comes out wrong: a character with no Unicode (in the default output its marker becomes
    U+FFFD), a lost CMap mapping, a damaged content stream, an operator that is dropped or reads the wrong
    operands, an image whose data cannot be read, a page without any `/MediaBox`;
  - an internal state is not expected: a tripwire, "should never arrive here", an internal misuse.
- **WARNING** when the PDF is damaged or does not follow the spec, and the engine goes on with a sound fallback,
  so the output may still differ from what the PDF intends. Examples:
  - a default width;
  - the "Unknown" substitute font;
  - a font without a name or subtype;
  - a `Q` without a `q`;
  - a skipped XObject that the resources do not define or that has an unknown type;
  - a `/Rotate` that is not a multiple of 90.
- **INFO** when the fallback gives what the PDF intends, or only a debug aid fails. Examples:
  - the built-in data of a standard font has no `Ascender`, so the font box gives it (`base_font.h:245`, `:273`).
    These were 18 of the 28 lines before;
  - a crop box larger than the media box is clipped to it, as the spec says (`page_dimension.h:419`);
  - a debug dump of a font failed.

### The one call that is split

`page_font.h:2268` says that a font's ascent and descent are both zero. Two branches follow it. Where the font box
has a usable top or bottom, that value replaces the zero. The call now first works out the height these
fallbacks will give. It logs `LOG_S(WARNING)` when that height is not zero, and `LOG_S(ERROR)` when it is (no
usable bound, or a top equal to the bottom, so the text has no height). The message text and the fallbacks are
as before. The change adds 11 lines, so the lines of `page_font.h` below 2268 move down by 11.

## The review and the fix-up

Codex reviewed `b144ab8` (`log-levels-external-review-codex.md`) and asked for changes: 7 major findings and 1
minor. The validation (`log-levels-external-review-validation.md`) checked each finding against the code. It
found most of them right. The first version had applied WARNING too widely: to failures that lose content.

- **42 calls are back at ERROR.** These are:
  - characters with no Unicode. The `GLYPH<…>` marker the first version relied on becomes U+FFFD in the default
    output (`keep_glyphs` is false, `text.h:546–554`), so the character is lost;
  - mapping failures in `cmap.h`, `font_cid.h` and `page_font.h`, which leave codes to be read as unrelated
    characters;
  - damaged content streams;
  - operators with too few operands (dropped) or too many (they read the first operands, not the last);
  - `page_xobject_image.h:1143`;
  - two tripwires that cannot fire (`stream.h:3182`, `page_xobjects.h:230`);
  - one call inside a comment (`page_font.h:1221`), which the first version had changed. It is changed back.
- **`font_cid.h:471` is no longer split.** The first version logged a missing `usecmap` parent at WARNING. A
  parent supplies the codespaces and mappings its child does not restate, so losing it loses text. The call is
  back to the single ERROR it was.
- **`page_font.h:2268` is split**, as described above.
- **Kept at the new level, against the review**, because the validation found the result sound:
  - `cmap.h:850`: no text is lost;
  - `text.h:1234`: the odd byte is not a whole code;
  - `stream.h:3166`: the name is not defined, so there is nothing to draw.
- **The counts are corrected.** There are 10 commented calls, not 8. The first version missed `page_font.h:1221`
  and `utils/files.h:80`.

Codex then checked the fix-up (`log-levels-fixup-check-codex.md`). It asked for changes again, with 2 major and
2 minor findings. Each was checked against the code and found right, and all four are fixed in the third commit:

- **The split at `page_font.h:2268` had the wrong condition.** It looked only at whether a bound was usable. With
  `/FontBBox [0 100 100 100]`, both bounds are usable but equal, so the text still had zero height while the call
  logged WARNING. The condition now uses the height the fallback gives.
- **`page_xobject_form.h:348` and `:362` are back at ERROR.** Plain form playback copes with a missing or broken
  `/BBox`, but a soft mask reads the same box without checking it (`stream.h:2497`). Codex's test hid the painted
  content completely. The soft-mask bug itself goes to the backlog.
- **The `case_14` wording is corrected.** Of its 10 ERROR lines, one is a real loss. The other nine are cautious:
  those glyphs are blank and come out as correct spaces. The message of `0722a0c` calls all ten "real losses".
  That commit is pushed, so its message stays as it is, and this report has the correct account.
- **The way out in the open question is corrected.** See below.

## An open question for the owner

`page_font.h:856`, `:897`, `:908` and `:1196` log a character code that has no Unicode. Each call serves two
paths, and it cannot tell them apart:

- a blank glyph later becomes a correct space, so nothing is lost;
- a visible glyph becomes U+FFFD, so the character is lost.

By the rule, the calls stay ERROR. On `case_14.pdf`, all 9 of these lines are blank glyphs (code 1), so in that
file they are noise.

One way out: log the code at WARNING here, and log the loss at ERROR at a later point, after the blank-glyph
check (`text.h:745`). Then only a visible glyph with no Unicode would print an error. The point where the marker
becomes U+FFFD (`text.h:554`) comes too early, before that check. This moves a log call to a new place, which this
task did not allow, so it is left to the owner (the ledger's question).

## Checks

The build is in `/tmp/loglevels/build`, configured as in `cli-implementation-report.md` (Release, C API, threaded
tests, Python), with `make -j10`. The package copy is `/tmp/loglevels/pkg` (the same `pkg.sh`). The numbers below
are for the last fix-up, unless they say otherwise.

- **The 18 `tests/data/cases` PDFs, through the quick start's "Read the text of every page"**
  (`docs/getting_started/quickstart.md`, with the path as its argument), at the default level:
  - before (the in-tree module of the parent commit): 6 of 18 files printed error lines, 28 in total:
    - `case_01`, `case_02`, `case_04` and `case_08`: 3 each;
    - `case_03`: 6;
    - `case_14`: 10.

    By message: 12 "no 'Ascender'", 6 "no 'Descender'", 9 "could not decode character" (all in `case_14`) and
    1 "Unknown CIDSystemInfo … Identity" (`case_14`);
  - after: **17 of 18 files print nothing on stderr.** `case_14` prints its 10 lines:
    - one real failure: "Unknown CIDSystemInfo" (`page_font.h:3010`). The page draws a bullet, and the text reads
      `r`, 9 times;
    - nine cautious lines: "could not decode character" (`page_font.h:856`). These glyphs are blank and come out
      as correct spaces, but the call cannot tell (the open question above);
  - the text of every page is the same before and after. The pages were compared one by one, because they arrive
    in the order they finish;
  - the docs-round report counted 15 of 18 files with error lines. This run, on the module of the parent commit,
    found 6. The difference was not looked into.
- **The CLI's `page` and `render` on the same 18 files with `--log-level error`:** all exit 0. Only `case_14`
  prints error lines, the same 10.
- **ctest** (`ctest -j6`): 17 of 17 passed. This includes the C runner and the C++ SDK runner, whose
  `log_callback` and default-level rows expect at least one ERROR record from `not_a_pdf.bin`. That load failure
  (`document.h:287`) stays ERROR.
- **pytest** `tests/test_unit_cli.py tests/test_unit_native_conformance.py -k log`: 7 passed. This includes
  `test_log_level_default_fatal`, which expects an `ERR|` line from `damaged_page.pdf`. A missing page object
  (`document.h:435`) stays ERROR.
- **`cargo test --locked`** (on `b144ab8`; Rust code is unchanged since): 30 passed.
- **The `page_font.h:2268` split, checked by hand** on small made-up PDFs: a TrueType font with `/Ascent 0
  /Descent 0`, a level of `warning` and a log callback. With `/FontBBox [0 100 100 100]` (top equal to bottom) the
  call logs ERROR. With an ordinary box, or with only one usable bound, the call is not reached at all: an earlier
  fallback (`page_font.h:2255`) has already replaced the zero metrics. So the WARNING branch is rare. Only the
  ERROR branch could be shown, and no test was added.
- **The full Python suite** (`.venv/bin/pytest -q --import-mode=append -p no:cacheprovider tests`, with the
  package copy and the CLI of `0722a0c`): 3,086 passed, 30 skipped, 3 failed. These are the same three as in the
  0.x step. Two are the known launcher-cache failures. The third, `test_assets_beside_the_native_module`, fails
  only because `DOCLING_PDF_RESOURCES` is set, and passes without it (2 of 2). The last fix-up changes two levels
  and one condition, so after it only the cases, ctest and the log tests were rerun.
- **Tests that check a log line's level:** none checks a level that changed, so no test was updated.
- `uv run pre-commit run --all-files` runs once at the end; its result is in the ledger row.

## Noticed, not changed (port, not bug hunt)

- **`/Rotate`:** for a `/Rotate` that is not a multiple of 90, the parser applies the angle as given
  (`page.h:1478`), but the renderer draws the page unrotated (`blend2d_renderer.h:2137`). Both log WARNING.
- **Warnings that are not warnings:** some WARNING calls report nothing wrong, e.g. "finished decoding
  content-stream!" (`stream_decoder.h:136`). Only ERROR calls were in scope. The default level `error` hides
  them.
- **The validation's list:** the validation names 12 older behaviour bugs. They go to the ledger's Post-v1
  backlog.

## Every call

Line numbers are those before this change (`git show b144ab8~1:<file>`). In `page_font.h`, the lines below 2268
have moved down by 11. "Throws" means the call is followed by a `throw`, and the exception then fails the operator
(`stream.h:628`), the page or the load.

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
| 3166 | ERROR | WARNING | Do names an XObject the resources do not define; skipped (nothing to draw) (the review asked for ERROR; kept: the name is not defined, so nothing exists to draw) |
| 3182 | ERROR | ERROR (unchanged) | cannot fire (the name was found just above): a tripwire (restored after the review) |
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
| 856 | ERROR | ERROR (unchanged) | a code with no Unicode mapping in the PDF; a GLYPH<…> marker that the default output turns into U+FFFD, so the character is lost (a blank glyph does become a correct space, but the call cannot tell; see Q) (restored after the review) |
| 897 | ERROR | ERROR (unchanged) | same as :856, for a CMap encoding (restored after the review) |
| 908 | ERROR | ERROR (unchanged) | same as :856, for an unknown encoding (restored after the review) |
| 1002 | ERROR, in a comment | unchanged | inside a /* … */ block, not compiled; left as is |
| 1196 | ERROR | ERROR (unchanged) | a code not in the font's encoding; the character is lost as at :856 (restored after the review) |
| 1221 | ERROR, in a comment | unchanged | inside a /* … */ block (:1210–1225), not compiled; left as is |
| 1394 | ERROR | ERROR (unchanged) | an embedded CMap stream cannot be decoded; the font loses its mapping and codes may come out as unrelated characters (restored after the review) |
| 1458 | ERROR | ERROR (unchanged) | a Type0 font with a broken /DescendantFonts; throws |
| 1475 | ERROR | WARNING | a font without /Subtype; treated as unknown type and parsing goes on |
| 1494 | ERROR | WARNING | a font without /BaseFont; the name stays "null" and parsing goes on |
| 1522 | ERROR | WARNING | a font without any name; the name stays "null" and parsing goes on |
| 1568 | ERROR | WARNING | a malformed /FontBBox; the default box is kept (the sibling "could not find font-bbox" is already WARNING) |
| 2268 | ERROR | WARNING / ERROR | ascent and descent are zero: split in two calls, WARNING when the font-box fallback gives a non-zero height, ERROR when the height stays zero (split after the review, condition fixed after the fix-up check) |
| 2602 | ERROR | WARNING | /Widths has the wrong length; the widths present are used |
| 2611 | ERROR | WARNING | a code past the end of /Widths; it gets no width and the default is used |
| 2719 | ERROR | ERROR (unchanged) | an entry of /W of an unknown type; throws |
| 2777 | ERROR | WARNING | a /ToUnicode that is a name; ignored, as the sibling for other non-streams (already WARNING) |
| 2951 | ERROR | INFO | only the debug dump of the descendant font failed |
| 2982 | ERROR | INFO | only the debug dump of the descendant font failed |
| 2996 | ERROR | ERROR (unchanged) | incomplete /CIDSystemInfo; no predefined CMap, so codes may come out as unrelated characters (restored after the review) |
| 3010 | ERROR | ERROR (unchanged) | a CIDSystemInfo the resources do not know; no CMap, codes may come out wrong (case_14: a bullet comes out as "r") (restored after the review) |
| 3050 | ERROR | ERROR (unchanged) | same as :3010, when the CMap resource cannot be loaded (restored after the review) |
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
| 323 | ERROR | ERROR (unchanged) | a malformed UTF-16 target in a CMap; that character is lost (its marker becomes U+FFFD) (restored after the review) |
| 329 | ERROR | ERROR (unchanged) | same as :323 (restored after the review) |
| 353 | ERROR | ERROR (unchanged) | same as :323 (restored after the review) |
| 360 | ERROR | ERROR (unchanged) | same as :323 (restored after the review) |
| 421 | ERROR | ERROR (unchanged) | a range entry outside the codespace; that mapping is lost (restored after the review) |
| 497 | ERROR | ERROR (unchanged) | a CMap operator with too few operands; throws |
| 519 | ERROR | ERROR (unchanged) | a CMap operator with too few operands; throws |
| 549 | ERROR | ERROR (unchanged) | beginbfrange without a count; the count is not set (not defaulted), so the range can be misread (restored after the review) |
| 597 | ERROR | WARNING | an empty endbfrange; skipped |
| 606 | ERROR | ERROR (unchanged) | endbfrange with fewer operands than its count; throws |
| 619 | ERROR, in a comment | unchanged | a // comment, not compiled; left as is |
| 629 | ERROR, in a comment | unchanged | a // comment, not compiled; left as is |
| 674 | ERROR | ERROR (unchanged) | a bfrange target of an unknown type; that range of mappings is lost (restored after the review) |
| 686 | ERROR | WARNING | a mapping outside the codespace; kept as the PDF gives it |
| 691 | ERROR | WARNING | a code mapped twice; the later mapping wins |
| 757 | ERROR | ERROR (unchanged) | invalid UTF-8 in a range target; the rest of the target is lost (restored after the review) |
| 809 | ERROR | ERROR (unchanged) | a range longer than its target array; the rest of the range is lost (restored after the review) |
| 830 | ERROR | ERROR (unchanged) | beginbfchar without a count; the previous count is reused, so entries can be lost (restored after the review) |
| 850 | ERROR | WARNING | endbfchar with fewer entries than its count; the missing ones are skipped (the review asked for ERROR; kept, the validation found no text lost) |

### `src/parse/pdf_resources/page_font/font_cid.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 248 | ERROR | ERROR (unchanged) | a malformed codespace range; codes of that range may be misread (restored after the review) |
| 273 | ERROR | ERROR (unchanged) | a malformed CID range; those mappings are lost (restored after the review) |
| 293 | ERROR | ERROR (unchanged) | a malformed CID char; that mapping is lost (restored after the review) |
| 471 | ERROR | ERROR (unchanged) | a CMap resource file is missing; for a usecmap parent the inherited mappings and codespaces are lost (only on a broken install: every bundled parent is there), otherwise throws (restored after the review) |
| 516 | ERROR | ERROR (unchanged) | a resource file is missing; throws |
| 559 | ERROR | ERROR (unchanged) | a CID table line with fewer columns; that CID loses its mapping (restored after the review) |
| 610 | ERROR | ERROR (unchanged) | a CID table entry that is not a code point; that CID is lost (its marker becomes U+FFFD) (restored after the review) |
| 617 | ERROR | ERROR (unchanged) | unreachable (the two branches before it cover every case); left as is |
| 655 | ERROR, in a comment | unchanged | a // comment, not compiled; left as is |
| 676 | ERROR, in a comment | unchanged | a // comment, not compiled; left as is |

### `src/parse/pdf_resources/page_font/glyphs.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 97 | ERROR | ERROR (unchanged) | a glyph name the glyph lists do not know; the character comes out as made-up text glyph[name] (restored after the review) |
| 156 | ERROR | ERROR (unchanged) | a resource file is missing; throws |
| 208 | ERROR | WARNING | a glyph name defined twice in a glyph list; the first one is kept |
| 212 | ERROR | ERROR (unchanged) | a glyph-list value that is not a code point; that name maps to made-up text (restored after the review) |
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
| 348 | ERROR | ERROR (unchanged) | a /BBox entry that is not a number; the box is partial, and a soft mask that uses it can hide the painted content (restored after the fix-up check) |
| 362 | ERROR | ERROR (unchanged) | a form without its required /BBox; the box is zero, and a soft mask that uses it hides the painted content (restored after the fix-up check) |

### `src/parse/pdf_resources/page_xobject_image.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 1143 | ERROR | ERROR (unchanged) | the raw image data cannot be read; if the decoded read fails too, the image is lost (restored after the review) |
| 1883 | ERROR | ERROR (unchanged) | an image file cannot be written; throws |
| 1899 | ERROR | ERROR (unchanged) | an image file cannot be read; throws |

### `src/parse/pdf_resources/page_xobjects.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 230 | ERROR | ERROR (unchanged) | cannot fire for a name that has() found: a tripwire (restored after the review) |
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
| 153 | ERROR | ERROR (unchanged) | extra operands; the operator reads the first ones, not the last, so the result is wrong (restored after the review) |
| 156 | ERROR | ERROR (unchanged) | second line of the :153 message (restored after the review) |
| 161 | ERROR | ERROR (unchanged) | too few operands; the operator is dropped and its effect lost (restored after the review) |

### `src/parse/pdf_states/grph.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 489 | ERROR | ERROR (unchanged) | too few operands; the graphics operator is dropped (restored after the review) |
| 632 | ERROR, in a comment | unchanged | a // comment, not compiled; left as is |
| 661 | ERROR | WARNING | a dash array of the wrong type; defaults to an empty array (solid line) |
| 676 | ERROR | WARNING | a dash phase of the wrong type; defaults to 0 |
| 697 | ERROR | WARNING | a flatness of the wrong type; defaults to 0 |

### `src/parse/pdf_states/shape.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 813 | ERROR | ERROR (unchanged) | extra operands; read from the first, so the path is wrong (restored after the review) |
| 816 | ERROR | ERROR (unchanged) | second line of the :813 message (restored after the review) |
| 825 | ERROR | ERROR (unchanged) | too few operands; the path operator is dropped (restored after the review) |

### `src/parse/pdf_states/text.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 257 | ERROR | ERROR (unchanged) | extra operands; read from the first, so the text position or state is wrong (restored after the review) |
| 260 | ERROR | ERROR (unchanged) | second line of the :257 message (restored after the review) |
| 269 | ERROR | ERROR (unchanged) | too few operands; the text operator is dropped (restored after the review) |
| 352 | ERROR | WARNING | Tf with operands of the wrong type; the current font is kept |
| 365 | ERROR | WARNING | Tf names a font the page does not have; falls back on the previous font (if there is none, :482 logs the loss at ERROR) |
| 409 | ERROR | WARNING | Tj with a number instead of a string (a damaged stream); nothing to show, the operator is skipped |
| 460 | ERROR | WARNING | a TJ item that is neither a string nor a number; the item is skipped |
| 482 | ERROR | ERROR (unchanged) | text in a font the page does not have and with no fallback; the text is dropped |
| 485 | ERROR | ERROR (unchanged) | the font keys that belong to the :482 message |
| 487 | ERROR | ERROR (unchanged) | last line of the :482 message |
| 1234 | ERROR | WARNING | a 2-byte string with an odd byte at the end; the last byte is dropped (the sibling "non-even values" is already WARNING) (the review asked for ERROR; kept: the odd byte is not a whole code) |
| 1369 | ERROR | ERROR (unchanged) | "should never arrive here": an internal state that is not expected |

### `src/parse/qpdf/stream_decoder.h`

| Line | Old | New | Reason |
|---|---|---|---|
| 119 | ERROR | ERROR (unchanged) | a damaged content stream; the rest of the stream, or all of it, can be lost even with the recovery (restored after the review) |
| 165 | ERROR | ERROR (unchanged) | same as :119, for one stream of a /Contents array (restored after the review) |
| 222 | ERROR | ERROR (unchanged) | the recovery of a damaged stream fails as well; content is lost (restored after the review) |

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
| 80 | ERROR, in a comment | unchanged | inside a /* … */ block (:70–106), not compiled; left as is |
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
