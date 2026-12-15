**Verdict: REQUEST CHANGES**

Reviewed `11c323d..9c46f5b`. Two independently reproduced rendering failures block approval.

1. **P1 blocking — Eager-image reuse still makes output depend on the route.**  
   **Classification: introduced** by the incomplete part 3 render fix.  
   **Evidence:** `src/capi/docling_pdf.cpp:553`; `src/render/blend2d_renderer.h:3810`.

   `is_eager()` compares rounded canvas dimensions and options, although different scales and forms can select different JPEG decode sizes.

   Reproduced entirely in memory: a 256×256 grayscale JPEG drawn at 31.99×31.99 points on a 200×200-point page. The identical final request, `render(2.0001)`, produces a 401×401 image:

   - Lazy page and eager-at-2.0001 page: identical.
   - Eager-at-2.001 page: **4,122 differing pixels**.
   - Eager-on-401×401-canvas page: **4,122 differing pixels**.

   This violates L236 even between two scale-form routes. The gate’s integer and half-integer scales miss it.

   **Fix:** require matching scale and geometry form before reusing an eager image. Add the fractional boundary case to the route tests. Also resolve the scale-versus-rounded-canvas decode boundary consistently with Q93.

2. **P1 blocking — Tiling-pattern images introduce an unaccepted output difference.**  
   **Classification: introduced.**  
   **Evidence:** `src/parse/pdf_states/bitmap.h:629`; `src/render/blend2d_renderer.h:3810`; `src/render/blend2d_renderer.h:4204`.

   Tile rendering uses an internal canvas configuration. The new re-decoder consequently changes image samples inside scaled patterns, including an eager page rendered at its own requested scale.

   Reproduced with deterministic 256×256 grayscale JPEG noise drawn at 128×128 pattern units, a 160×160-unit tiling cell, and a filled 200×200-point page. At eager scale 1, rendered at scale 1:

   | Pattern matrix scale | Before the render fix versus 7.28.0 | Tip versus 7.28.0 |
   |---|---:|---:|
   | 0.25 | 0 differing pixels | **10,075** |
   | 0.5 | 0 differing pixels | **10,754** |

   These are outside the documented page-level classes A–D: the page uses neither another render scale nor an eager canvas route. The report’s own-scale parity claim therefore needs qualification.

   **Fix:** add this fixture to parity coverage and disclose the difference under L139/L143. Preserve the previous output where compatible with the render rule; otherwise obtain explicit owner acceptance with visual evidence before approval.

3. **P2 should fix — Python’s unknown-status fallback contradicts Q98.**  
   **Classification: pre-existing implementation defect; exit-blocking for the newly adopted growth contract.**  
   **Evidence:** `src/python/native.cpp:96`, `src/python/native.cpp:896`; `docs/api/spec.md:283`.

   For a future status such as 99, `make_error()` selects the base `Error`, then converts its category through nanobind’s closed enum caster. That conversion rejects an unregistered number, losing the promised base error. The `category` getter also converts through the closed enum caster. This is a source-traced finding; I did not run a substituted library returning status 99.

   **Fix:** preserve unknown error categories through an open enum conversion, including the getter, and test an unregistered status through the actual error translator.

The freeze inventory checks passed: **206 functions**, classes **148 core / 27 shim / 31 provisional**, **28 types**, and **164 constants plus the ABI macro**, without omissions, duplicates or numeric mismatches. Provisional marks agree across the header, spec and bindings. I found no additional issue in the enum mappings, overlay defaults, test ports, ICPP1 copies, README changes, or deletion callers.

Validation performed:

- Python conformance selection: **1,216 passed, 26 approved skips, eight file-writing cases deselected**.
- Focused Python editor and compat checks: **nine passed**.
- Direct C ABI probes: all eight unknown value sets and an unknown overlay bit refused with `is_modified=0`; short picture struct refused; two extended-stride pictures accepted.
- Existing native binaries: cancellation, worker containment, locale, page finalization and run lifecycle passed; lifecycle reported **20 iterations, zero failures**.
- Existing Rust unit-test binary: **three passed**.
- Concurrent JPEG re-decodes: **64 renders across four threads**, stable.
- Independent inventory checks, provisional-mark checker, deletion searches, and range scans for concrete private paths and private IPv4 addresses.
- Final Git status matched the initial status; no files were changed.

Not checked: fresh builds, full corpus/conformance reruns, Windows, CI or sanitizers. Existing gate binaries supplied runtime evidence; Q104 remains open.

