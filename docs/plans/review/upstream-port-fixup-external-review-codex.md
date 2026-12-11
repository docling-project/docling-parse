What this change does: `365364f` preserves unknown Python visibility values as numeric enum members. `5458838` replaces repeated clip scans and per-region paint updates with binary search, a shared paint log and stack-tail removal.

**One should-fix finding**

1. **The timing test weakly guards a return of the per-glyph quadratic scan** — **introduced**, `tests/test_unit_text_visibility_cost.py:43–48`.

   The ordinary-text baseline performs expensive occlusion checks: its 40,000 painted glyphs are compared against up to 16,384 non-covering rectangles. Consequently, the assertion allows approximately **2.6–2.7 seconds**, although the fixed clipping case takes approximately **0.27 seconds**.

   The test rejects the complete old tracker: I measured **5.28 seconds** against a **0.58-second** baseline. However, that combines three quadratic paths. An independent workload isolating the old per-glyph scan—`q BT … 7 Tr (A) Tj ET 0 0 612 792 re f Q`, repeated—took **0.25 / 0.65 / 1.97 seconds** at 20,000 / 40,000 / 80,000 repetitions. Its classification is entirely `painted`, and its quadratic work fits comfortably below the test’s 40,000-object allowance.

   A regression replacing only the binary search with the old scan therefore has substantial room to escape this guard. This is supported by the isolated-path measurements; I did not build a partial-reversion binary under the read-only constraint.

   **Change:** retain the combined workload, and add an isolated region-lookup scaling check. Use sufficiently separated sizes and repeated measurements, or deterministic operation counts, so unrelated occlusion work and single-sample scheduling noise cannot conceal the regression.

**Implementation assessment**

- **Finding 1 is fixed.** Both constructor and row getter preserve unknown values, including `−2³¹`, `−99`, `99` and `2³¹−1`. Members retain their numeric value, compare equal to that integer and are cached consistently with the other output sets. C’s I32 column, C++’s fixed-underlying-type enum and Rust’s `Unrecognized(i32)` already preserve the number.
- **No classification regression found in finding 4’s implementation.** The predecessor tracker is byte-identical to upstream #501’s tracker at `074afd4`. I independently compared **1,252 crafted and deterministic randomized pages** using existing pre-fix and fixed binaries: char, word and line visibility, text and rendering modes matched exactly.
- Those probes included 0/1/63/64/65/66/128 paints, partial and full paints, adjacent regions, multiple shows, nested and unbalanced `q`/`Q`, nested `BT`, and Form XObjects.

The equivalence also follows from the connected decoder’s invariants:

- Every observed operator first calls `restore_to(stack.size())` (`src/parse/pdf_decoders/stream.h:2956`). Active region depths therefore remain nondecreasing, making tail removal equivalent to the old filtering.
- Region intervals are disjoint `(begin, end]` intervals while the show counter increases. Searching for the first end **greater than or equal to** the glyph order preserves both boundary ties and gaps.
- Each region’s paint-log interval contains exactly the paints previously delivered to that region. An everywhere paint returns true immediately; exactly 64 box paints retain intersection testing; the 65th makes the region painted everywhere.

For reachable ordered streams, tracker work is bounded by **O(operators + regions + paints + glyphs × log regions + 64 × glyphs)**, plus the unchanged, capped occlusion checks. Storage is **O(regions + paints)**. The fallback still scans all regions, but I found no decoder path reaching it before the existing upstream signed show-counter overflow.

No introduced iterator invalidation, out-of-range indexing or integer-overflow defect was found. Stored indices survive vector growth, and paint-prefix counts are bounded by the allocated paint-log length. The unchanged signed `instr_count` increments (`src/parse/pdf_states/text.h:414,431`) remain an **upstream** limitation after more than `INT_MAX` successful shows on a worker; this prevents an unconditional guarantee covering literally every input.

**Validation and privacy**

The focused suite passed **27 tests**, including both unknown-value tests and the timing test. No private paths, hostnames, credentials or unexpected personal data were found in either patch; commit metadata contains normal author/sign-off attribution.

No files were created or changed. I did not rebuild, run sanitizers, simulate a slow machine or rerun the 6,908-page corpus. Findings 2 and 3 remain outside this fix-up, as decided in L278.

**Verdict: APPROVE WITH CHANGES.**