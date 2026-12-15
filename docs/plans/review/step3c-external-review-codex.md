REQUEST CHANGES

1. **P1 — Source distributions omit required headers.** `CMakeLists.txt:312`, `MANIFEST.in:7–14`.
   **Introduced by 3c; blocking:** enabling the C API by default makes the existing manifest omission a default build failure. Neither `include/docling_pdf.h` nor `include/docling_pdf.hpp` enters the sdist. An in-memory evaluation of the manifest confirmed both are excluded while their consuming translation units are included. Setuptools has no extension declaration that supplies these headers automatically. Builds from the sdist therefore fail; the checkout-based wheel probes miss this path. Both workflows invoke `uv build` (`checks.yml:103`, `wheels.yml:31`).
   **Fix:** add `recursive-include include *.h *.hpp`. Check the resulting archive and build a wheel from that archive in an isolated location.

2. **P2 — Closing a row-accessed `CellTable` retains its page storage.** `src/python/native.cpp:209–213`, `src/python/native.cpp:243–246`.
   **Introduced by 3c; blocking:** `t[0]` initializes eleven owning columns in `t.columns`. The inherited `Table.close()` and context-manager exit release only the base table handle; they never reset this cache. Thus `t[0]; t.close()` keeps the page storage alive even after every returned row, memoryview, page, parser, and run is gone. Retaining closed tables can accumulate entire pages despite the documented release contract.
   **Fix:** bind `CellTable.close()` and `__exit__` to release the base handle and reset `columns`. Existing `Cell` objects retain their shared ownership independently. Add a release check covering closure after row access, both with and without surviving rows.

The existing local module passes **58/58 conformance tests**. The saved ASan proof and failing ownerless-column bite support the explicit 3c lifetime exit: the revised read reaches intercepted `memcpy`, after competing owners are dropped. The GIL release/lock ordering, shutdown branches, read-only view ownership and strides, exception mapping, and migration boundaries show no additional blocker.

The MSVC export-check implementation and reported bites are consistent with the L54 evaluation-order evidence. Packaging changes preserve library-relative loading and the recorded Windows runtime repair. The benchmark supports L57’s O8 closure as a bounded design measurement; it establishes no broader throughput guarantee. No scope expansion requiring correction was found.

Not rerun: builds, sanitizers, Windows, repair tools, cibuildwheel, or CI; platform conclusions remain bounded by the recorded evidence.
Risk: source installation remains broken until finding 1 is fixed; closed tables retain storage until finding 2 is fixed.

