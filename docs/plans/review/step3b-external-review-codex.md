REQUEST CHANGES

1. **P1 — SDK spans can outlive their storage.** `include/docling_pdf.hpp:276–280`, also `:151–166`.
   **Introduced by 3b; blocking.** `auto px = page.render(1.0).pixels().as_span();` compiles, but both temporary owners die at the semicolon, leaving `px` dangling immediately. Text and shape rows likewise return ownerless `string_view`/`span` values. This conflicts with rule 2 and `docs/api/spec.md:35`. The ASan test retains whole columns (`tests/cpp/test_sdk_conformance.cpp:372–388`), so it does not exercise these escapes.
   **Fix:** retain the owner in exported span/row views. Any deliberately borrowed conversion needs explicit lifetime documentation and protection against temporary-owner calls. Add an ASan case that saves the extracted view, destroys the owners, then reads it.

2. **P2 — Error handling depends on function-argument evaluation order.** `include/docling_pdf.hpp:642`, repeated throughout the SDK; `tests/c/c_consumer.c:308`, `:324`, `:345`, `:492`, `:542`.
   **Introduced by 3b; blocking.** In `detail::check(dpdf_parser_create(..., &err), err)`, the second argument may be evaluated before the native call fills `err`. The SDK then throws a generic message and leaks the allocated error. The C consumer uses the same pattern; when evaluated in that order, expected-error rows receive NULL and fail their error-detail checks. Consequently, the arm64 passes do not establish that the GitHub x86_64 GCC step works. The SDK tests only require a nonempty message (`tests/cpp/test_sdk_conformance.cpp:157`), which accepts the fallback.
   **Fix:** sequence every call: `const auto status = dpdf_…(..., &err); detail::check(status, err);`. Apply this to the C runner too, and assert that a known native error message survives SDK translation.

Read-only verification passed using the existing macOS binaries: C conformance **49/49**, C++ **49 rows plus closed**, concurrent parser creation, the existing TSan-instrumented creation test, and the export check (**36 symbols, all `dpdf_*`). Both headers passed standalone syntax checks.

The shared-buffer ownership chain, optional log level, font-initialisation mutex and locked `is_initialised()` match the slice contracts. The setter race is already recorded as B11 under the startup-only restriction. Export filtering covers bundled static libraries. The TSV provides a captured compatibility oracle, cross-checked against legacy Python; it is not an independent PDF semantic oracle. The sanitizer bites support column ownership and L29, with the span gap above.

Not checked: no fresh build, ASan rerun, Windows, x86_64 execution or GitHub CI. Iterator lifetimes remain tied to their `Column` or `Run` objects.

