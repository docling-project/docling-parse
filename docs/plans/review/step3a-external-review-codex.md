**APPROVE WITH CHANGES**

No blocking parser-path correctness defect found.

1. **P2 — The reference cannot detect omitted transfers.** `tests/cpp/test_page_finalization.cpp:267` calls `finalize()` before taking the reference snapshot. Omitting the `word_cells` transfer would therefore leave both reference and tested results empty; coverage does not require word or line cells. The dangling-pointer bite check proves a different failure mode. **Classification:** introduced by 3a; nonblocking given the regression evidence and complete current transfers. **Fix:** capture table values/counts and creation flags from the decoder before finalization, then compare them with storage.

2. **P2 — The eager image is read before engine destruction.** `tests/cpp/test_page_finalization.cpp:314` hashes `result.image_data` while the engine lives and retains only the digest. Consequently, `step3a3-implementation-report.md:111` overstates the lifetime proof: an image borrowing worker memory could pass. Current `get_canvas()` does allocate owned storage. **Classification:** introduced by 3a; nonblocking test/report gap. **Fix:** retain the image buffer and shape, destroy the engine, then hash and compare.

3. **P2 — Native consumption is narrower than Python consumption.** `app/run_scaling.cpp:728–746` omits cell clipping fields and reads only widget/hyperlink counts. Python reads clipping coordinates (`docling_pdf/pdf_parser.py:605`) and materializes widget fields and hyperlink coordinates/URI (`:695`, `:725`). Thus the “same native data” claim in `python-binding-gate.md:31` is incomplete. **Classification:** introduced by 3a; nonblocking under L46’s context-only treatment of this legacy comparison. **Fix:** consume those fields natively and update the specification before using the drivers for the post-5b comparison.

The remaining review checks support approval:

- Documents, ordering, in-memory loading, engine structure, threads, queue bound, release policy and document timer scopes align. The optimized macOS binary retains the RGB conversion loop. Sixteen recorded script/lock hashes match `9cb5cf4`, committed before measurement; published numbers trace to that revision. No remaining caller needs the removed CLI options.
- Finalization transfers the required state; successful publication follows decoder destruction. Page errors, eager-render failures, cancellation and fatal unwinding release decoder state. The Python getters, moved queries, duplicate removal and empty-destructor removal look correct.
- The existing closure executable passed independently. Saved sanitizer logs confirm the clean run and heap-use-after-free bite. Stack checks were disabled globally, so this is bounded heap-lifetime evidence, not full stack-safety certification. The 4b/4c/4e deferrals are appropriate.
- Recorded regression and full-suite results support unchanged outputs, with the same two tooling failures. A sanitizer CI job need not block 3a under Q16. However, clean `checks.yml` runners currently skip this test: their preceding unit-only pytest selection does not download the corpus.

Not checked: fresh builds, Windows or sanitizer reruns; no files changed. Remaining risk: the proof gaps above and the explicitly deferred render-cache work.

