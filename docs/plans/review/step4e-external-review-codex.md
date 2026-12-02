REQUEST CHANGES

1. **[P2, blocking] `append()` loses the supplied-password flag.**  
   [include/docling_pdf.hpp:1732](<repo>/include/docling_pdf.hpp:1732) routes failures through generic `edit()`, which defaults `PasswordError.password_supplied` to false. Reproduced with `encrypted.pdf` and password `"wrong"`: Python `open()` reports true; `append()` reports false. Rust preserves it correctly. **Introduced: 4e.2a; exposed by 4e.3.**  
   **Fix:** use `source.throw_load_error()` for append failures, as open does, and test a supplied wrong password.

2. **[P2, blocking] An existing parity test silently stopped exercising eager rendering.**  
   [tests/test_regression_native_parity.py:513](<repo>/tests/test_regression_native_parity.py:513) replaces `PageRequest.all(doc, **options)` with a request omitting `eager`. Whole-document cases now render on the caller thread, while `_compare_render()` still labels the comparison “eager.” Worker-render regressions can escape this test. **Introduced: 4e.3.**  
   **Fix:** restore `PageRequest.all(doc, **options)`.

3. **[P2, blocking verification gap] The required proofs omit mutation-after-decode and generation preservation.**  
   [tests/cpp/test_run_lifecycle.cpp:335](<repo>/tests/cpp/test_run_lifecycle.cpp:335) changes output options **before** decoding; neither editor lifecycle case changes page content after taking the detached page. Separately, [tests/cpp/test_sdk_conformance.cpp:889](<repo>/tests/cpp/test_sdk_conformance.cpp:889) and the other runners’ `unchanged` checks compare only bytes and page count. A refusal that invalidates existing views would pass. **Introduced: 4e.1 and 4e.2a tests; propagated through 4e.4.**  
   **Fix:** mutate the same page after decoding, then release and compare; retain a page view across applicable refused edits and verify it remains valid. A direct mutation-and-close smoke check passed during this review.

4. **[P2, nonblocking engine issue] Metadata refusals exceed the documented B43 exception.**  
   [docs/api/spec.md:1136](<repo>/docs/api/spec.md:1136) groups refused arguments under unchanged bytes. However, [src/edit/catalog_ops.h:118](<repo>/src/edit/catalog_ops.h:118) creates `/Info` before validating keys and validates subsequent keys while writing. Reproduced: `add_metadata(infos={".": "changed", "/": "bad"})` raises `InvalidEditError` but retains `"."` and changes bytes, in both legacy and native editors. **Pre-existing engine behavior; documentation overclaim introduced with 4e.2b.**  
   **Fix:** document this partial-failure case, add a regression case and backlog entry; defer engine changes under L42.

Read-only verification passed: C and C++ each 750 rows; Python’s directly invoked runner 750 rows and all 12 editor cases; both editor lifecycle cases once. Header, Rust bindings and library exports have identical sets of 177 function names. Legacy editor paths are unchanged.

Not rerun: builds, sanitizers, corpus parity, Rust/MSRV tests or other platforms. Sanitizer and corpus conclusions remain bounded by the implementation reports.

