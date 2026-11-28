APPROVE

No findings.

- `tests/cpp/test_page_finalization.cpp:299–313`: the two fixtures collectively detect each dropped assignment. Dropping angle gives bounds `[595.2, 0, 1437.12, 595.2]`; dropping delta gives `[-595.2, 0, 0, 841.92]` on the rotated page. Dropping origin leaves `[122.727, 328.366, 490.906, 749.728]` on the offset page. Each fails the assertion.
- The oracle is independent of the frame fields under test. Input corners are hard-coded and verified against the PDFs using qpdf. Expected minima are zero; expected extents come from the separate page-dimension member, unaffected by dropping those assignments.
- Existing assertions remain intact. Both existing Python-on and Python-off executables passed, including both new frame checks.

Not checked: fresh builds, compiled mutation runs or sanitizer reruns; mutation sensitivity was checked analytically and with an in-memory calculation. No files changed or network actions taken.