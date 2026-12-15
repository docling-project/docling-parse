**REQUEST CHANGES**

Reviewed `c1ed750..20c7c19`. Two P2 findings and one P3 documentation correction.

1. **P2 should fix — Annotation and soft-mask roots escape the 32-form depth count. Classification: introduced.**

   Evidence: `src/parse/pdf_decoders/stream.h:2028` guards only `do_form()`. Annotation appearances enter interpretation directly at `src/parse/pdf_decoders/page.h:1308`; soft-mask groups do likewise at `src/parse/pdf_decoders/stream.h:2481`.

   I reproduced this in both parser and editor: a chain of 33 `/Subtype /Form` streams fails as `OverLimitError` through page content, but succeeds when its first form is an annotation appearance or soft-mask group. Those paths fail only at 34 forms. This misses L205’s decided limit.

   **Fix:** use the same scoped form guard for these direct form-stream entries. Add boundary tests proving 32 succeeds and 33 fails through appearances and soft masks, in parser and editor.

2. **P2 should fix — The public memory-option contract incorrectly promises counting across runs. Classification: introduced contract mismatch; the underlying reset is pre-existing.**

   Evidence: `docs/api/spec.md:201` says pages are “counted across its runs.” However, `src/engine/docling_threaded_base.h:775` clears the counter, and every `end_run()` reaches that reset at `src/engine/docling_threaded_base.h:1097`. The new release-count test at `tests/c/c_consumer.c:3195` covers only one run.

   Reproduction: with one parser and `release_native_memory_every_n_pages=2`, two completed one-page runs produce **zero** release records. One two-page run produces one.

   **Fix:** preserve the existing engine behavior and document that counting restarts per run. Extend the release-count test across two runs. Counting across runs instead would require an intentional engine change.

3. **P3 minor — B57 overstates the reduction at run end. Classification: introduced.**

   Evidence: `docs/api/spec.md:205` and `docs/plans/review/step5c-part1-b57-memory.md:94` claim a reduction of up to nine tenths **at the end of the run**. The measurement table at `docs/plans/review/step5c-part1-b57-memory.md:60–65` shows approximately **33–79%** at run end. The roughly **89%** reduction is after unload: 1,522 → 187 MiB.

   **Fix:** distinguish run-end RSS from RSS after unload in the report summary and spec.

The remaining inspected changes align with the owner’s decisions. The axis-box correction follows the boundary filter; caps reach parser and editor; password candidates are prepared once and remain immutable; and Rust `Bytes` retains its buffer with slices borrowed from its owner. I found no weakened reference comparisons or additional unaccepted page-output changes. None of the eight listed backlog candidates needs promotion into part 1 based on this review.

Validation performed against the existing part-1 build outside the repository:

- Python conformance: **1,072 passed**, eight file-output rows deselected.
- Version and `sys.maxsize` tests: **2 passed**.
- Native `worker_containment`: **passed** with the resource environment configured.
- Parity self-check: **11 perturbations caught**.
- In-memory recursion probes through page content, appearances, patterns, Type 3 glyphs and soft masks: self-recursion correctly produced `DamagedError`; the depth probes exposed finding 1.
- Privacy scans of changed tracked snapshots and commit messages found no concrete home/private/session paths, current hostname or checked private-name markers.

The working tree remains clean, and the in-tree binaries retain their reported original hashes.

Not rerun: full corpus parity, full C/C++/Rust suites, bindgen, Linux/Windows checks or a fresh build. Findings 1 and 2 remain unresolved contract gaps.
