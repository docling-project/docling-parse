APPROVE

No findings.

- **Sdist inputs:** `MANIFEST.in:9` includes both public headers. In-memory manifest evaluation also confirms inclusion of the C API export files (`.exp`, `.map`), native sources, vendored sources, CMake files and local build script. No additional omitted build input found. B13 remains outside this fix-up’s scope.
- **Storage release:** `src/python/native.cpp:214–219` releases the base handle and resets the column cache. Both bindings invoke it (`native.cpp:400–401`). Read-only probes passed for no row access, repeated close, exceptional context exit, surviving rows/views, copied tables and independent tables. No other wrapper caches owning columns.
- **Regression test:** `tests/test_unit_native_conformance.py:399–467` passes on the existing macOS module; all **60 conformance tests pass**. Reproducing the old base-method dispatch in memory makes both new cases fail with `(14687984, 14687984)`, confirming the test detects retained storage. The Linux `mallinfo2` structure and accounting are correct by inspection; unsupported platforms skip.
- **Other changes:** The stub matches the overrides. Existing checks remain intact; no regression found.

Not rerun: sdist/wheel builds, actual pre-fix binaries, sanitizers or Linux execution.
Remaining uncertainty: Linux heap thresholds and old/new pass-fail behavior have not been demonstrated on this host.