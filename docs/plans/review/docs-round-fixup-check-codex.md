What this change does: `9e5f930` corrects the earlier documentation review and adds required markers. Three MINOR issues remain; no BLOCKER or MAJOR issues were found.

1. **MINOR — Encoded-image wording still promises stored bytes.**  
   [docs/concepts/rendering.md:58](docs/concepts/rendering.md:58). **Finding 3 is partly resolved.**

   JPEG 2000, JBIG2 and CCITT extraction removes transport filters before returning codec bytes. Those can differ from the stored stream. An in-memory CCITT probe with either ASCII85 or Flate wrapping stored 20 bytes but returned the original 14 codec bytes. This follows [page_xobject_image.h:1190](src/parse/pdf_resources/page_xobject_image.h:1190).

   **Fix:** Say these formats preserve their codec bytes after transport filters are removed. Qualify the following Flate sentence as referring to Flate-only sample images.

2. **MINOR — Other CMake generators also use `--config`.**  
   [docs/getting_started/installation.md:62](docs/getting_started/installation.md:62). **Introduced by this fix-up.**

   “Other generators ignore it” is false for Ninja Multi-Config and Xcode. The installed `cmake --help-manual cmake-generators.7` explicitly documents that Ninja Multi-Config selects `build-<Config>.ninja` using `--config`.

   **Fix:** Replace that sentence with “Single-configuration generators, such as Unix Makefiles and Ninja, ignore it.” The amended build, install and test commands themselves resolve finding 2.

3. **MINOR — The blanket claim that other calls are quick remains inaccurate.**  
   [docs/concepts/threads-errors-memory.md:48](docs/concepts/threads-errors-memory.md:48). **Finding 10 is partly resolved.**

   The added exceptions are correct, but `decoded_image()` still decodes samples, allocates an RGBA buffer and converts every pixel on each call ([docling_pdf.cpp:2382](src/capi/docling_pdf.cpp:2382)). Releasing an active run can also wait for workers: its destructor calls `end_run()` to cancel and join ([docling_pdf.cpp:272](src/capi/docling_pdf.cpp:272)).

   **Fix:** Delete “The other calls are quick.” Optionally mention image decoding and worker shutdown explicitly.

The disposition of all 13 original findings is:

| Finding | Result |
|---|---|
| 1 — C page errors | Resolved: reports failures, releases errors in the loop, continues and returns failure. |
| 2 — Visual Studio commands | Resolved; new explanatory error reported above. |
| 3 — Encoded-image bytes | Partly resolved; see above. |
| 4 — C argument evaluation | Resolved by passing `&err` and dereferencing inside the helper. |
| 5 — Load-error categories | Resolved: all five existing exception classes are listed. |
| 6 — Migration mappings | Resolved: boundary-dependent rectangle and table non-emptiness match the code and probes. |
| 7 — Font reproducibility | Resolved: the revised text limits the claim to font selection. |
| 8 — Positional `renderable` | Resolved: incorrect aside removed. |
| 9 — Benchmark installation | Resolved: wording matches CMake install rules. |
| 10 — Costly calls | Partly resolved; see above. |
| 11 — Markers | Resolved under L319’s rule; 14 markers added. |
| 12 — Build-cache workaround | Resolved: warning box and packaging marker present. |
| 13 — Acronyms | Resolved: repositories explained and “CI” replaced. |

Validation: all three changed C programs passed syntax checks; live C API probes confirmed page-error handling and missing-file diagnostics. Image extraction and migration probes matched the observations above. No broken relative links or anchors, privacy leaks, README workaround hints, unmarked new workarounds, or new legacy discussion outside migration were found.

No files were modified. Native/site builds and Windows/Linux execution were not rerun.

**Verdict: APPROVE WITH CHANGES.**

