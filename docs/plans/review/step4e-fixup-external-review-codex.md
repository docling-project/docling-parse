APPROVE

No findings. The fix-up implements L107 and closes the earlier findings without introducing a defect:

- `include/docling_pdf.hpp:1732`: append failures preserve their error category and use the source’s password flag. Python inherits the fix; C and Rust remain correct.
- `tests/test_regression_native_parity.py:513`: restores the original eager-render request.
- `tests/cpp/test_run_lifecycle.cpp:337`: mutates after decoding, then releases the editor before comparing. The recorded eight-failure bite is plausible.
- `tests/c/c_consumer.c:1734`: retains a view across refused edits; failed setup fails the row. This covers 58 nonempty-document cases. The generation-bump bite follows the actual validation path.
- `docs/api/spec.md:1137`: both added clauses match the code. B46 remains intentionally deferred, without a regression row.

No changes beyond L107 were found.

Read-only verification passed: all four conformance runners, 750 rows each; both new password cases; the changed lifecycle case; refused-edit/view probes and metadata partial-failure probes.

Not rerun: builds, sanitizers, mutation bites, corpus, full suites or other platforms. Existing binaries were used; no files were changed.

