REQUEST CHANGES

1. **MAJOR — Nonzero font-box bounds do not guarantee usable geometry.**  
   `src/parse/pdf_resources/page_font.h:2269`

   The two “usable” flags check each bound’s magnitude and plausibility, not their separation. With `/Ascent 0 /Descent 0 /FontBBox [0 100 100 100]`, both flags are true, so the new branch logs WARNING. The unchanged assignments then set ascent and descent to 100, producing zero-height cells.

   An in-memory Helvetica example containing `(ABC) Tj` produced cells with `y0 == y1 == 52` and extracted `A\nB\nC`. The parent build reported ERROR; the fix-up reported none.

   **Fix:** choose WARNING only when the metrics produced by the existing fallback form a usable, nondegenerate vertical extent. Preserve the message and assignments. The split otherwise preserves the original control flow and message.

2. **MAJOR — The form counter-evidence establishes recovery only for ordinary playback.**  
   `src/parse/pdf_resources/page_xobject_form.h:348`, `:362`

   Soft-mask decoding calls this same parser and then uses `form.get_bbox()` without checking validity (`src/parse/pdf_decoders/stream.h:2497`). Consequently, these downgraded records also cover actual content loss.

   In-memory alpha-mask probes confirmed it: a valid `/BBox [0 0 200 100]` showed the painted blue rectangle; removing `/BBox`, or using `[0 0 200 /Bad]`, hid it completely. Both malformed cases emitted ERROR in the parent build and no ERROR in the fix-up.

   **Fix:** restore ERROR at both calls under the current level-only scope, and correct their report justifications. Repairing soft-mask geometry can remain in the backlog; suppressing its existing failure diagnostics is the change under review.

3. **MINOR — The report and commit message still misclassify nine benign diagnostics.**  
   `docs/plans/review/log-levels-implementation-report.md:110`; commit `0722a0c` message

   The report says both kinds of `case_14` records are real failures; the commit message calls all ten lines “real losses.” Yet the report itself correctly explains at lines 89 and 113 that nine records concern blank glyphs recovered as correct spaces. Only the CIDSystemInfo record identifies the bullet-to-`r` decoding loss.

   **Fix:** describe ten retained ERROR records: one identifying wrong text and nine conservative diagnostics for successfully recovered spaces.

4. **MINOR — The suggested logging location would retain the blank-glyph noise.**  
   `docs/plans/review/log-levels-implementation-report.md:92`

   Logging “where the marker becomes U+FFFD” means `text.h:554`, before the blank-glyph check at `text.h:745`. Those same nine spaces temporarily become U+FFFD there, so this proposal would still report them as losses.

   **Fix:** state that any future loss diagnostic must run after blank-glyph recovery. The question fairly describes the current tradeoff, and leaving that implementation change to the owner is appropriate.

The remaining requested checks pass: accepted restorations are present; `font_cid.h` equals the baseline byte-for-byte; the commented call is restored; and normalizing level tokens leaves only the documented font split. All 177 report rows match the code: 43 WARNING, 12 INFO, 111 unchanged ERROR, one split, and ten comments. The counter-evidence for `cmap.h:850`, `text.h:1234`, and `stream.h:3166` is sound for the described unavailable entries, incomplete code, and unresolved object.

The 18-case replay reproduced the reported ERROR counts. No prohibited private content was found in either log commit’s diff or message. Probes used existing native builds; builds and test suites were not rerun. No files were written.

