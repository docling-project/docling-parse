REQUEST CHANGES

Locations use the report’s pre-change line numbers unless stated otherwise. The recovery behavior described below is pre-existing; this commit introduces the suppression of its failure records at the default `error` level.

1. **MAJOR — Failed character decoding is not a harmless fallback.**  
   Affected calls: `src/parse/pdf_resources/page_font.h:856,897,908,1196`; `src/parse/pdf_resources/page_font/cmap.h:323,329,353,360`; `src/parse/pdf_resources/page_font/font_cid.h:610`; `src/parse/pdf_resources/page_font/glyphs.h:97,212`.

   These paths replace an undecodable character or mapping with diagnostic text. They do not recover its Unicode. Moreover, the report’s justification that a visible `GLYPH<…>` marker remains in the text is incorrect for normal output: `decode_config::keep_glyphs` defaults to false (`config.h:97`), and `pdf_states/text.h:546–554` replaces these markers with U+FFFD. Blank glyphs can subsequently become spaces; visible unresolved glyphs remain replacement characters. The lowercase `glyph[…]` paths instead expose fabricated diagnostic text.

   The page continuing does not make its text complete or correct. **Fix:** retain ERROR at these calls and correct the report’s marker-preservation justification. The pre-existing WARNING sibling at `page_font.h:1010` is outside this review’s scope.

2. **MAJOR — Partial or unsuccessful stream recovery is hidden.**  
   Affected calls: `src/parse/qpdf/stream_decoder.h:119,165,222`.

   Recovery does not guarantee a sound result. At `:119` and `:165`, a tokenizer failure after delivering some objects keeps those objects and loses the remainder. When no objects were delivered, recovery can also return nothing: `inflate_prefix()` returns an empty string for unsupported filter chains, and `decode_damaged_stream()` returns without recovering content when its prefix is empty or has no suitable boundary. At `:222`, parsing even the recovered prefix has failed.

   These cases include truncated text, missing drawing operations and entirely missing streams. Existing WARNING records elsewhere do not establish successful recovery. **Fix:** retain ERROR at all three calls; keep the recovery behavior unchanged.

3. **MAJOR — A referenced `usecmap` parent is a required dependency for inherited mappings.**  
   Location: `src/parse/pdf_resources/page_font/font_cid.h:471`, specifically the new WARNING at commit line 475.

   `required=false` means “return instead of throwing”; it does not mean the inherited entries are optional for correct decoding. The source explicitly says the parent supplies codespaces and mappings the child does not restate (`:190–193`). For example, the bundled `90ms-RKSJ-V` resource inherits `90ms-RKSJ-H` and supplies vertical overrides. Losing its parent loses the base mappings and codespace.

   Retaining the child’s entries is useful partial recovery, but cannot justify calling the result sound. **Fix:** keep the missing-parent record at ERROR and correct the report’s “optional parent” classification. The split itself preserves the original message and return/throw behavior.

4. **MAJOR — Several mapping failures can produce incorrect text without a later ERROR.**  
   Affected calls:

   | File | Calls that should remain ERROR |
   |---|---|
   | `src/parse/pdf_resources/page_font.h` | 1394, 2996, 3010, 3050 |
   | `src/parse/pdf_resources/page_font/cmap.h` | 421, 549, 674, 757, 809, 830, 850 |
   | `src/parse/pdf_resources/page_font/font_cid.h` | 248, 273, 293, 559 |

   These paths fail to decode a mapping stream, omit required mapping entries or codespaces, truncate a target, or proceed with an invalid entry count. This can bypass the character-failure diagnostics in finding 1: `page_font.h:850–852` and `:888–893` interpret an unmapped code of at least 32 as a Unicode scalar. A missing mapping can therefore yield an unrelated character rather than a marker or ERROR.

   Two report reasons are specifically unsound. At `cmap.h:549`, the code does **not** default `bf_cnt` to zero: it returns without assigning it, and the constructor initializes only `char_count`. At `:830`, keeping the previous `char_count` can omit entries from the current block. The uninitialized/stale-count behavior is pre-existing, but its diagnostic should not be demoted as successful recovery.

   **Fix:** retain ERROR at the listed calls and correct their report reasons. No decoding behavior change is requested.

5. **MAJOR — Failed operators and incorrect operand selection are classified as successful recovery.**  
   Affected calls: `src/parse/pdf_states/global.h:153,156,161`; `src/parse/pdf_states/shape.h:813,816,825`; `src/parse/pdf_states/text.h:257,260,269,1234`; `src/parse/pdf_states/grph.h:489`.

   The too-few-operands branches return false, so callers abandon the requested operation. These include transformations, text positioning and path construction; their effects are lost. This is the same failure outcome used to justify retaining ERROR at `pdf_decoders/stream.h:628,633`.

   The extra-operands branches also do not establish the report’s claimed sound result. They return true without discarding leading operands, and callers read from index zero. For example, `99 10 20 Td` moves by `(99,10)`, rather than using the final two operands. The graphics-state verifier explicitly removes excess leading operands; these verifiers do not. Separately, `text.h:1234` explicitly discards an unmatched byte from a text string.

   **Fix:** retain ERROR at these calls. Operand handling and byte recovery remain pre-existing issues, outside this step.

6. **MAJOR — The claimed geometry fallbacks do not always produce usable geometry.**  
   Affected calls: `src/parse/pdf_resources/page_font.h:2268`; `src/parse/pdf_resources/page_xobject_form.h:348,362`.

   At `page_font.h:2268`, ascent and descent can remain zero because both subsequent assignments depend on usable font-box bounds. A nonempty font with zero descriptor metrics, an unusable box and no embedded glyph bounds consequently produces zero-height text geometry. The renderer skips sufficiently small text geometry at `blend2d_renderer.h:3161`. The report’s unconditional “falls back on the font box” reason is therefore false.

   For forms, a missing or malformed `/BBox` leaves zero or partial bounds and `valid_bbox=false`. Ordinary form playback omits the required clip, while soft-mask decoding uses `form.get_bbox()` unconditionally (`stream.h:2497`). An alpha-mask group with the zero default box consequently has no covered area and can hide the painted content.

   **Fix:** preserve ERROR for these unrecovered outcomes; WARNING is justified only on a path that actually obtains usable fallback geometry. Correct the report’s reasons without changing geometry behavior.

7. **MAJOR — Missing drawing content and image-read failures are hidden.**  
   Affected calls: `src/parse/pdf_decoders/stream.h:3166,3182`; `src/parse/pdf_resources/page_xobjects.h:230`; `src/parse/pdf_resources/page_xobject_image.h:1143`.

   A `Do` operation that cannot resolve its XObject returns without drawing it. This is a failed requested operation, analogous to the retained ERROR for text whose font cannot be resolved. The unknown-subtype branch likewise has no drawing fallback; if unreachable under the current containers, it is an internal-state tripwire.

   The image-data catch also does not establish successful recovery. If both raw and decoded reads fail, both buffers are null; codec data is initialized from the null raw buffer, and bitmap processing reaches its “no usable pixel data” path (`bitmap.h:1603`). The image has been lost. The already-WARNING decoded-data catch is pre-existing, not evidence that this downgrade is correct.

   **Fix:** retain ERROR at these four calls. Malformed, unused resource entries may still be skipped at WARNING; an invoked drawing operation failing is different.

8. **MINOR — The report and commit message miscount commented occurrences as active calls.**  
   Locations: `docs/plans/review/log-levels-implementation-report.md:13–16,224,423`.

   There are **ten**, not eight, commented baseline occurrences. Besides the eight correctly identified, `page_font.h:1221` is inside the block comment spanning `:1210–1225`, and `utils/files.h:80` is inside the block spanning `:70–106`.

   Consequently, the commit changes **12 active** calls to INFO, not 13, and leaves **69 active** calls unchanged at ERROR, not 70. One commented occurrence changes to INFO; nine commented occurrences remain unchanged. The baseline contains 167 active calls and ten commented occurrences.

   **Fix:** correct the classifications, counts and corresponding commit-message claim. No engine behavior change is needed.

The completeness check passes: all 177 baseline occurrences appear exactly once, and every reported level matches `b144ab8`. Normalizing level tokens leaves only the documented `font_cid.h` split as a code difference; its message and control flow are preserved. No default-level, API or unrelated documentation change is included.

The named C, C++, Python, CLI and Rust log tests do not assert levels changed by this commit. Their ERROR expectations use the unchanged load/page failures. No prohibited private paths, hostnames, repository names or credentials were found; the scratch paths use the allowed `/tmp/loglevels/` form.

Builds and tests were not rerun. Execution counts remain the supplied report’s evidence. No files were written.

