# The log levels: validation of the external review

The review is `review/log-levels-external-review-codex.md` (REQUEST CHANGES, 7 MAJOR findings, 1 MINOR). It reviews
commit `b144ab8` and its report `review/log-levels-implementation-report.md`. Every claim below was checked against
the code at `b144ab8~1` (the line numbers are from before the change, as in the report). Nothing was built.
`tests/data/cases/case_14.pdf` was read with the in-tree Python module of the parent commit.

The owner's rule (L317, L318): a harmless fallback, where the program goes on and the result is sound, becomes
WARNING (output may differ from the PDF's intent) or INFO (it does not). A real failure, where an operation fails,
a page or document errors, or data is lost or wrong, stays ERROR. Only log levels change.

Two points apply to the whole review:

- The report often argues "the cause is the PDF, not the engine" or "the page goes on". That is not the owner's
  test. The test is whether the result is sound. A damaged PDF can still lose text, and then the rule says ERROR.
- Every behaviour the review describes is pre-existing. The commit introduces only one thing: at the default level
  `error`, these records no longer reach the user. "Introduced" in the tables below means exactly that.

Verdicts: LEGITIMATE, LEGITIMATE-MINOR, OVER-CAUTIOUS, WRONG, NOISE.

## Finding 1: failed character decoding — LEGITIMATE

The report says a visible `GLYPH<…>` marker stays in the text. That is false by default. `keep_glyphs` defaults to
false (`src/parse/config.h:97`), and `src/parse/pdf_states/text.h:546–554` turns any text that starts with `GLYPH<`
into U+FFFD. A glyph with no ink then becomes a space in `add_cell` (`text.h:745–757`); a visible one stays U+FFFD.
The lowercase `glyph[…]` markers are not caught by that check and reach the text as they are.

| Call | Claim | Verdict | Introduced? | Recommendation | Evidence |
|---|---|---|---|---|---|
| `page_font.h:856` | a code with no Unicode is lost | LEGITIMATE; one call serves both a sound and an unsound path | introduced | restore ERROR (see note) | `page_font.h:854–861`, `text.h:546–554`, `text.h:745–757` |
| `page_font.h:897` | same, for a CMap encoding | LEGITIMATE; serves both | introduced | restore ERROR (see note) | `page_font.h:893–901` |
| `page_font.h:908` | same, unknown encoding: `GLYPH<UNKNOWN>` | LEGITIMATE; serves both | introduced | restore ERROR (see note) | `page_font.h:905–913` |
| `page_font.h:1196` | code not in the font's encoding: `GLYPH<c>` | LEGITIMATE; serves both | introduced | restore ERROR (see note) | `page_font.h:1190–1200` |
| `cmap.h:323`, `:329`, `:353`, `:360` | a malformed `/ToUnicode` target becomes `GLYPH<cmap:…>` | LEGITIMATE | introduced | restore ERROR | `cmap.h:321–364`; at use, `page_font.h:842–844` returns the marker with no log |
| `font_cid.h:610` | a bundled CID table entry is not a code point: `GLYPH<cid:…>` | LEGITIMATE-MINOR (bundled data; does not fire on the shipped tables) | introduced | restore ERROR (a broken bundled table is an internal fault) | `font_cid.h:606–615` |
| `glyphs.h:97` | an unknown glyph name gives the text `glyph[name]` | LEGITIMATE-MINOR | introduced | restore ERROR | `glyphs.h:96–100`; the only unguarded caller reads the bundled standard-font metrics, `base_font.h:445`; every caller in `page_font.h` checks `glyphs.has()` first (`:3275–3380`) |
| `glyphs.h:212` | a bundled glyph-list value that is not a code point gives `glyph[…]` | LEGITIMATE-MINOR (bundled data) | introduced | restore ERROR | `glyphs.h:209–214` |

Note on the four `page_font.h` calls. The level is decided when the code is looked up, before `add_cell` knows if
the glyph has ink. A blank glyph comes out as a space, which is sound: this is what all 9 lines on `case_14` are
(see below). A visible glyph comes out as U+FFFD, which is lost text. The second case is the common one, so the
owner's rule points to ERROR. The cost: these lines come once per character, and `case_14` prints 9 lines again for
spaces that come out right. The report already left this call to the owner. If the owner wants neither the noise
nor the silence, the log has to move to `text.h` after the blank-glyph check. That is a log move, not only a level
change, like the `font_cid.h` split. It is not recommended in this step.

## Finding 2: partial stream recovery — LEGITIMATE

| Call | Claim | Verdict | Introduced? | Recommendation | Evidence |
|---|---|---|---|---|---|
| `stream_decoder.h:119` | a damaged content stream loses what follows the damage; recovery runs only when nothing was delivered and can return nothing | LEGITIMATE | introduced | restore ERROR | `stream_decoder.h:117–131`; `decode_damaged_stream` returns early on no cut or an empty prefix, `:184–196`; `inflate_prefix` is empty for any filter chain but plain `/FlateDecode`, `:228–240` |
| `stream_decoder.h:165` | same, for one stream of a `/Contents` array | LEGITIMATE | introduced | restore ERROR | `stream_decoder.h:162–170` |
| `stream_decoder.h:222` | parsing the recovered prefix failed too | LEGITIMATE | introduced | restore ERROR | `stream_decoder.h:211–224` |

The one sound case (the error sits after the last operator) cannot be told apart here. The loss case is the usual one.

## Finding 3: the `usecmap` parent — LEGITIMATE

| Call | Claim | Verdict | Introduced? | Recommendation | Evidence |
|---|---|---|---|---|---|
| `font_cid.h:471` (new WARNING at `b144ab8` line 475) | a missing parent loses its codespace and mappings; it is not optional | LEGITIMATE | introduced | restore ERROR; simplest is to undo the split and keep the one original call | `font_cid.h:189–192` (the parent supplies what the child does not restate); `required=false` is passed only by the parent lambda, `font_cid.h:483–486` |

The WARNING branch can fire only for the bundled CMap files: an embedded CMap's `usecmap` is only reported, never
read (`page_font.h:1402–1412`). All bundled parents are present in the same folder as their child (checked for every
`usecmap` under `docling_pdf/pdf_resources/cmap-resources`). So the branch fires only on a broken install, which is
an internal fault: ERROR either way.

## Finding 4: mapping failures — LEGITIMATE, one call OVER-CAUTIOUS

The key claim holds: for Identity-H and CMap encodings, a code of 32 or more without a mapping is read as a Unicode
value, with no log (`page_font.h:850–852`, `:888–893`). So a lost mapping gives wrong text silently. `case_14` shows
it (below).

| Call | Claim | Verdict | Introduced? | Recommendation | Evidence |
|---|---|---|---|---|---|
| `page_font.h:1394` | the embedded encoding CMap cannot be read; the font goes on without it | LEGITIMATE | introduced | restore ERROR | `page_font.h:1381–1395` |
| `page_font.h:2996` | incomplete `/CIDSystemInfo`: the font has no Unicode source at all | LEGITIMATE | introduced | restore ERROR | `page_font.h:2994–2999`; reached only with no `/ToUnicode` (`:2935–2939`) |
| `page_font.h:3010` | unknown CIDSystemInfo: no Unicode source | LEGITIMATE | introduced | restore ERROR | `page_font.h:3006–3019`; `get_supplement` returns -1 for an unknown pair, `font_cids.h:78–94` |
| `page_font.h:3050` | a known CIDSystemInfo whose bundled CMap does not load | LEGITIMATE | introduced | restore ERROR | `page_font.h:3036–3056` |
| `cmap.h:421` | a non-identity bfrange entry outside the codespace is skipped | LEGITIMATE | introduced | restore ERROR | `cmap.h:414–429`; the identity sibling is WARNING because skipping it gives the same result as the fallback |
| `cmap.h:549` | the report says the count "defaults to 0" | LEGITIMATE; report reason wrong | introduced (level); pre-existing (the count) | restore ERROR | `cmap.h:549–551` returns without setting `bf_cnt`; the constructor sets only `char_count`, `cmap.h:97–99`; `bf_cnt` is declared without a value, `:85` |
| `cmap.h:674` | a bfrange target of an unknown type: the range is lost | LEGITIMATE | introduced | restore ERROR | `cmap.h:672–675` |
| `cmap.h:757` | invalid UTF-8 in a range target: the rest is dropped | LEGITIMATE-MINOR (the target comes from `to_utf8`, which only returns valid UTF-8, so this hardly fires; `:742` already warns) | introduced | restore ERROR | `cmap.h:742–761`, `:283–366` |
| `cmap.h:809` | a range longer than its target array: the rest of the range is lost | LEGITIMATE | introduced | restore ERROR | `cmap.h:794–811` |
| `cmap.h:830` | beginbfchar without a count keeps the old count, so entries of this block can be lost | LEGITIMATE | introduced | restore ERROR | `cmap.h:817–832`, `:838–846` |
| `cmap.h:850` | fewer entries than the count | OVER-CAUTIOUS: the PDF has no more entries to read, so nothing it holds is lost; `:840` already warns about the mismatch | — | keep WARNING | `cmap.h:836–852` |
| `font_cid.h:248` | a malformed codespace range is ignored | LEGITIMATE (codes of that range split wrongly) | introduced | restore ERROR | `font_cid.h:238–250`; used for embedded CMaps too, `page_font.h:1412` |
| `font_cid.h:273` | a malformed cid range is ignored | LEGITIMATE | introduced | restore ERROR | `font_cid.h:256–275` |
| `font_cid.h:293` | a malformed cid char is ignored | LEGITIMATE | introduced | restore ERROR | `font_cid.h:281–295` |
| `font_cid.h:559` | a bundled CID table line with too few columns | LEGITIMATE-MINOR (bundled data; every shipped `cid2code.txt` has a fixed column count) | introduced | restore ERROR | `font_cid.h:555–561` |

## Finding 5: operator operand checks — LEGITIMATE, one call OVER-CAUTIOUS

Both claims hold. Too few operands: `verify` returns false and every caller returns at once, e.g. `text.h:317`,
`shape.h:277`, `global.h:170`. The operator's effect is lost, the same outcome as `stream.h:628`, which stays ERROR.
Extra operands: the text, path and `cm` verifiers return true without removing anything, and the callers read from
index 0 (`text.h:319–320`). The graphics-state verifier removes the leading operands (`grph.h:473–484`). The code's
own message says so: "we can continue but might have incorrect results!".

| Call | Claim | Verdict | Introduced? | Recommendation | Evidence |
|---|---|---|---|---|---|
| `global.h:153`, `:156` | extra operands for `cm`: the wrong ones are used | LEGITIMATE | introduced | restore ERROR | `global.h:151–158`, caller `:170` |
| `global.h:161` | too few for `cm`: the transformation is lost | LEGITIMATE | introduced | restore ERROR | `global.h:161–165` |
| `shape.h:813`, `:816` | extra operands for a path operator | LEGITIMATE | introduced | restore ERROR | `shape.h:811–818` |
| `shape.h:825` | too few: the path operator is lost | LEGITIMATE | introduced | restore ERROR | `shape.h:825–830` |
| `text.h:257`, `:260` | extra operands, e.g. `99 10 20 Td` moves by (99, 10) | LEGITIMATE | introduced | restore ERROR | `text.h:255–262`, `:317–322` |
| `text.h:269` | too few: the text operator is lost | LEGITIMATE | introduced | restore ERROR | `text.h:269–274` |
| `grph.h:489` | too few: the graphics operator is lost | LEGITIMATE | introduced | restore ERROR | `grph.h:487–494` |
| `text.h:1234` | an odd last byte of a 2-byte string is dropped | OVER-CAUTIOUS: half a code is no character, so no text is lost; the same event already logs WARNING two lines up (`text.h:1225–1228`) | — | keep WARNING | `text.h:1225–1236` |

## Finding 6: geometry fallbacks — LEGITIMATE for the font, partly for forms

| Call | Claim | Verdict | Introduced? | Recommendation | Evidence |
|---|---|---|---|---|---|
| `page_font.h:2268` | ascent and descent can stay zero, so text gets zero height and is not drawn | LEGITIMATE; one call serves both a sound path (the font box gives the values) and an unsound one (the box is not usable) | introduced | restore ERROR; a split like `font_cid.h` (WARNING when both values come from the box) would fit the rule better | `page_font.h:2264–2281`; `invalid_vertical_metrics` is set only in the box branch above, `:2253–2261`, so no glyph-box fallback runs; the renderer skips a cell lower than 0.5 px, `blend2d_renderer.h:3161`, height from the cell box, `:2378–2389` |
| `page_xobject_form.h:348` | a non-number `/BBox` entry leaves a partial box | serves both: ordinary form playback has no clip and draws everything (sound, may differ from intent: WARNING); a soft-mask group uses the box anyway (can hide content) | introduced | keep WARNING; the soft-mask use of an invalid box is a behaviour bug for the backlog | `page_xobject_form.h:337–351`; clip only when `has_bbox()`, `stream.h:2198–2201`; soft mask uses `get_bbox()` without the check, `stream.h:2497` |
| `page_xobject_form.h:362` | a missing `/BBox` leaves a zero box | serves both, as `:348` | introduced | keep WARNING; same backlog item | `page_xobject_form.h:360–363`, `stream.h:2497` |

Disagreement with the review on the form calls: the loss comes from the soft-mask code ignoring `has_bbox()`, not
from the missing box. On the ordinary path (the common one) the fallback is sound.

## Finding 7: drawing content and image data — mixed

| Call | Claim | Verdict | Introduced? | Recommendation | Evidence |
|---|---|---|---|---|---|
| `stream.h:3166` | `Do` with an unresolvable XObject loses a drawing | OVER-CAUTIOUS: the name is not defined, or the object was not usable and was already reported at WARNING (`page_xobjects.h:285`, `:316`, `:453`); a load exception propagates and does not land here. Nothing the PDF holds is lost. Unlike `text.h:482`, where the text bytes exist. | — | keep WARNING | `stream.h:3164–3168`; `has()`, `page_xobjects.h:195–207`; unknown types are never stored, `page_xobjects.h:450–454` |
| `stream.h:3182` | the unknown-subtype branch has no drawing fallback | LEGITIMATE-MINOR: the branch cannot be reached (`has()` is true only for the three stored types) | introduced | restore ERROR, as a tripwire (the rule keeps "should not happen" at ERROR) | `stream.h:3170–3184`, `page_xobjects.h:210–231` |
| `page_xobjects.h:230` | "unknown xobject" hides a failure | LEGITIMATE-MINOR: both callers check `has()` first, so it cannot fire | introduced | restore ERROR, as a tripwire | `stream.h:3023–3024`, `:3164–3170` |
| `page_xobject_image.h:1143` | the raw image data cannot be read: the image is lost | LEGITIMATE (if the raw read fails, the decoded read of the same bytes fails too; the later record is only WARNING, `bitmap.h:1603`) | introduced | restore ERROR | `page_xobject_image.h:1136–1160`, `:1172–1177` |

The review's reason for `:3182` and `page_xobjects.h:230` (hidden failures) is wrong: they never fire. The ERROR
conclusion still holds by the tripwire rule.

## Finding 8: the counts — LEGITIMATE-MINOR

Both lines are inside block comments at `b144ab8~1`: `page_font.h:1221` in the block `:1210–1225`, and
`utils/files.h:80` in the block `:70–106` (an old `list_files` kept as a comment). A scan of all 177 occurrences,
tracking `//`, `/* … */` and strings, finds exactly 10 in comments:
`page_font.h:1002`, `:1221`; `cmap.h:619`, `:629`; `font_cid.h:655`, `:676`; `page_xobjects.h:388`; `grph.h:632`;
`to_json.h:228`; `utils/files.h:80`.

## Corrected counts

At `b144ab8` (what the commit did):

| Result | Calls |
|---|---|
| ERROR to WARNING | 85 |
| ERROR to INFO | 12 |
| ERROR, unchanged | 69 |
| split in two (`font_cid.h:471`) | 1 |
| active calls | **167** |
| in a comment: changed to INFO (`page_font.h:1221`) | 1 |
| in a comment: unchanged | 9 |
| **total** | **177** |

The commit message ("13 become INFO, 70 stay ERROR, 8 are in comments") and the report's table need these numbers.
The comment line at `page_font.h:1221` changed level for nothing; it can go back to keep "comments left as is" true.

After the recommendations above (42 calls back to ERROR, the split undone): 43 WARNING, 12 INFO, 112 ERROR, 167
active calls. The four `page_font.h` calls of finding 1 are 4 of the 42; if the owner keeps them at WARNING, it is
47 WARNING and 108 ERROR.

## `case_14.pdf`

Of the calls that would go back to ERROR, only two fire on `case_14`: `page_font.h:856` (9 times) and
`page_font.h:3010` (once). No other call in the restore list fired there before the change, so these 10 lines are
all that would come back.

- **`page_font.h:856`, 9 times: no text is lost.** Page 3 draws each list item as `/G1 1 Tf <00720001> Tj`
  (font `JansonTextLTStd-Roman-Identity-H`, Identity-H, no `/ToUnicode`). Code 1 has no Unicode, so it becomes a
  `GLYPH<c=1,…>` marker, then U+FFFD, and then a space in `add_cell` because the glyph has no ink. The text reads
  `r Database performance …`: the space is right. The report's line "the code-1 characters are dropped later on" is
  wrong: they become spaces.
- **`page_font.h:3010`, once: real wrong text, small.** The font is Adobe-Identity-0, so no Unicode source exists.
  The other code in the same string, 0x0072, is 32 or more, so it is read as U+0072 and the text shows `r` where
  the page draws a bullet (`•`). That happens 9 times on page 3, with no other log. So the one ERROR line points at
  real wrong text.
- Not part of this commit, but it shows the gap: page 3 has 229 U+FFFD characters in the "Highlights" block (font
  `HelveticaNeueLTCom-Roman`, glyph names `g3`…`g115`, no `/ToUnicode`). That is real lost text. It is logged at
  WARNING ("glyph-index name … emitting marker", `page_font.h:3213`) before and after the change, so no ERROR line
  reports it. That call was not in scope (only ERROR calls were checked), but it is the same kind of loss as
  finding 1.

## Backlog (pre-existing behaviour, for the ledger's Post-v1 backlog)

1. `cmap.h:85`, `:549`: `bf_cnt` has no initial value; a `beginbfrange` without a count leaves it unset (or stale),
   and `endbfrange` then reads it.
2. `cmap.h:830`: a `beginbfchar` without a count reuses the previous block's count.
3. `cmap.h:846–855`: with an odd number of operands, `endbfchar` reads one past the end (the guard checks `2*i`, not
   `2*i+1`).
4. `cmap.h:421–428` with `:757`: a range whose target list is empty calls `tgts.back()` on an empty list.
5. `cmap.h:353–364`: after a bad code point the marker is set, but the loop goes on appending to it.
6. `text.h:255–262`, `shape.h:811–818`, `global.h:151–158`: extra operands are not removed, so the operator uses
   the first ones (`grph.h:473–484` removes them).
7. `page_font.h:850–852`, `:888–893`: an unmapped code of 32 or more is read as a Unicode value without any log
   (on `case_14` a bullet reads as `r`).
8. `page_font.h:3006–3019`: a CIDSystemInfo with a newer supplement than the bundled one gets no mapping at all,
   instead of using the newest bundled supplement; Adobe-Identity gets the misleading "Unknown CIDSystemInfo".
9. `page_font.h:2264–2281`: when ascent and descent are zero and the font box is not usable, text gets zero height
   and the renderer does not draw it.
10. `stream.h:2497`: a soft-mask group without a valid `/BBox` uses the zero or partial box and can hide content.
11. `page_font.h:3210–3215`: glyph names like `g68` (glyph indices) become U+FFFD; `case_14` page 3 loses 229
    characters this way, logged only at WARNING.
12. `stream_decoder.h:228–240`: recovery of a damaged stream works only for plain `/FlateDecode`; other filter
    chains lose the whole stream.
