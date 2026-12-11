**Verdict: REQUEST CHANGES**

P1 is corrected. P2 preserves unfamiliar levels during ordinary delivery, but one overflow path still changes their number.

1. **P2 should fix — Overflow replaces an unfamiliar negative level with `info`.**  
   **Classification: pre-existing; exit-blocking against P2’s Q98/L257 completeness requirement.**

   Evidence: `src/python/native.cpp:117` initializes `dropped_level` to `info` (0); `:137–138` takes the maximum against that sentinel; `:155` restores it after every drain. Consequently, dropped levels below zero cannot survive into the summary. The callback uses signed `int32_t`, and `docs/api/spec.md:289` places no nonnegative restriction on unfamiliar levels. Its overflow contract requires the highest dropped level (`:483–484`).

   Reproduced through the installed native callback: queue 1,024 warning records, then six level-`-1` records. Draining delivers `(LogLevel.info, "6 log records dropped")`; the required level is `LogLevel.unrecognized_-1`. Ordinary delivery preserves `-1` correctly.

   **Fix:** initialize the maximum from the first dropped record, then apply `std::max` to subsequent drops. Verify both negative-only and mixed-level overflow. This affects forward compatibility with a library emitting negative levels; current named levels are unaffected.

2. **P2 should fix — Overlapping pattern cells still violate route equality.**  
   **Classification: upstream; backlog under L42. This does not block this fix-up.**

   Evidence: `src/parse/page_items/render_instructions.h:894–905` reconstructs translated bitmap instructions without copying `redecode_`. Overlapping cells use these copies at `src/render/blend2d_renderer.h:4255`.

   In-memory reproduction: extend the nested fixture’s inner bounding box to `[0 0 240 160]`, retain its 160-unit step, and move the 128-unit image to x=100. At scale 1, lazy versus eager-1 rendering differs by **7,613 pixels**, maximum **7/255**. The omission exists in baseline `2c1d106`; the eager calls retain 7.28.0’s behavior.

   **Fix later:** preserve the re-decoder in translated copies and add an overlapping-cell route test.

What I ran and verified:

- Focused Python checks: **1,259 passed, 26 skipped, eight file-writing cases deselected**, using disabled bytecode, `-p no:cacheprovider` and memory capture.
- Live 7.28.0 replay reproduced all four committed pixel hashes. Nested-pattern, form, Type 3 procedure and soft-mask probes matched at their eager scales; crops and canvas forms agreed. Observed legacy differences were class A.
- Unknown-level callback and overflow probes, including signed 32-bit endpoints, exposed finding 1.
- Existing C++ lifecycle binary: **20 iterations, zero failures**. Existing Rust unit/log binaries: **four tests passed**.
- **29 existing fixtures byte-identical**; both pattern generators reproduce their committed bytes. No expectations, tolerances or skips were weakened.
- Stub regenerated entirely in memory: identical. Four-language route wiring and documented Rust log-level fallback agree with the implementation.
- Commit-message and changed-blob privacy scans found no violations. Git status, protected-directory inventory and native-binary hashes remained unchanged.

Not checked: fresh builds, full corpus, full native conformance reruns, Windows or Rust 1.75. P1’s negative control used saved pre-fix pixels; the annotation-appearance probe was blank in both versions, so that path has source-trace coverage only.