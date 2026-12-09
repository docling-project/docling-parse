**Verdict: REQUEST CHANGES**

1. **P1 blocking — A magnified outer pattern makes nested images decode finer than 7.28.0 at the eager scale.**  
   **Classification: introduced** by `5e9577d`.

   Evidence: `src/render/blend2d_renderer.h:118` includes the current tile’s scale in `decode_scale()`, and `:4222` passes that result down as the next tile’s floor. This accumulates the finest ancestor scale instead of preserving the page’s scale.

   Reproduced entirely in memory with the fixture’s JPEG noise: a 200 × 200 page; an outer 80-unit cell with matrix scale 2; an inner 160-unit cell with matrix scale 0.5, drawing the image into 128 × 128 units. At eager 1 → render 1, the inner tile draws at scale 1, but inherits floor 2:
   
   - Pre-fix package versus 7.28.0: **0 differing pixels**.
   - Fix-up versus 7.28.0: **11,801 differing pixels**, maximum **9/255** per channel.
   - Fix-up lazy, eager-1 and eager-2 routes agree with each other.

   This is outside class E: the differing call renders at its own eager scale. It also contradicts `docs/api/spec.md:878`.

   **Fix:** preserve the original page floor through nested tiles, while using each tile’s own scale locally. For example, set the child floor to `decode_floor_ > 0.0 ? decode_floor_ : decode_scale()`. Add this nested-pattern case against 7.28.0; retain the existing references.

2. **P2 should fix — Python still drops log records carrying a newer log level.**  
   **Classification: pre-existing code; exit-blocking against Q98’s ABI contract.**

   Evidence: `src/python/native.cpp:167` passes `r.level` through nanobind’s closed enum conversion. `LogLevel` is absent from the open-enum list at `:812`. Yet `docs/api/spec.md:288` explicitly permits unfamiliar callback levels.

   I invoked the installed C callback with a known level and level 99, then drained the Python queue. The known record arrived; level 99 produced an unraisable `ValueError: 99 is not a valid LogLevel.` and its record was lost.

   **Fix:** give `LogLevel` the existing `_missing_` mechanism and deliver `output_enum(r.level)` to the callback. Add an unknown-level callback check. This is separate from F3’s status-code fix, which works.

The remaining checks passed. F1’s shared reuse check covers page renders and crops; the crop slot keys on the requested scale, and decoded images are built independently. F3 preserves status 99, the base `Error` and the library message through the actual translator. Q104 uses the shared form guard across the relevant entries.

What I ran and verified:

- Focused Python conformance, pattern and re-decode tests: **1,253 passed, 26 skipped, eight file-writing cases deselected**, using `-p no:cacheprovider`, memory capture and disabled bytecode writes.
- Form-recursion tests: **three passed**. Additional in-memory Type 3 and pattern-entry probes accepted eight forms and returned `over_limit` at nine through both parser and editor.
- Negative controls: all **three F1 cases, two F2 references and the F3 test fail before the fixes**.
- Existing native cancellation, worker containment, comma-locale and lifecycle binaries passed; lifecycle reported **20 iterations, zero failures**. Existing Rust unit binary: **three passed**.
- Fixture comparison: **24 existing fixtures byte-identical**, only the three deep fixtures changed, plus the two additions. Regenerating the deep fixtures in memory at 32 and eight reproduced their respective committed bytes exactly.
- No existing expectations, tolerances or skips were weakened. Stub comparison passed. Privacy scans of all four commit messages and changed tracked blobs found no violations.
- Final Git status matched the initial status; no files were changed.

Not checked: fresh builds, full corpus or full C/C++/Rust conformance reruns, Windows, CI or sanitizers. Runtime checks used existing scratch binaries.