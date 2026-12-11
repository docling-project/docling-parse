**APPROVE WITH CHANGES**

1. **P3 — Spec overpromises section names for allocation failures.** `docs/api/spec.md:418–419`  
   **Introduced by this fix-up; documentation only.** The sentence promises a message naming the section, including alongside out-of-memory `INTERNAL`. However, `read_section` rethrows `bad_alloc` unchanged (`src/capi/docling_pdf.cpp:749–751`), and `guarded` uses its original `what()` (`:518–520`), which need not identify the section.  
   **Fix:** qualify the section-name guarantee as applying to qpdf and other non-allocation reader exceptions. Keep the code unchanged.

No blocking implementation finding. Section exceptions abort the call; the builder’s `unique_ptr` destroys the incomplete snapshot, and output publication occurs only after success. Qpdf mapping matches the existing load mapping; `bad_alloc` reaches `INTERNAL`. Successful reader paths are unchanged.

All four new runner branches actually call `document_info` and compare its status; none passes vacuously. Independently ran **22 Python DocumentInfo rows**, including the damaged fixture. Direct C probing confirmed `UNSUPPORTED`, `out == NULL`, and a section-naming message; both healthy fixtures succeeded. Fixture regeneration matched in memory. No unrelated scope expansion found.

Not checked: rebuilt binaries, allocation-failure injection, sanitizers, corpus replay, or independent C++/Rust runs and bites. Runtime checks used existing binaries; no files changed.