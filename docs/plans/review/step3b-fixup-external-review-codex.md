APPROVE

No findings.

- **Borrowing:** The deleted rvalue overloads correctly block spans, borrowed rows and column iterators from temporary columns, plus `Run::begin()` from temporary runs. Scalar rows, range-for over temporary columns/runs, and chained operations on named columns remain valid. `Run::end()` returns an ownerless sentinel and is safe.
- **Tests and documentation:** The static asserts test rvalue calls correctly and fail against the old header on both Clang and GCC. Additional syntax checks covered `at()`, `end()`, const temporaries and legitimate usage. The spec and plan match L54’s borrowing contract.
- **Errors:** Reference/pointer binding defers error-detail reads until after the native call on all conforming C++20/C implementations, including MSVC. Cleanup covers failure paths, page errors returned with `DPDF_OK`, and both NULL-guarded C calls. The new test checks the exact native message and category.
- **Regression check:** Both consumers pass syntax checks with Apple Clang 21 and GCC 16.2 under strict warnings. No existing assertion was weakened.

Not checked: runtime/sanitizer reruns, MSVC compilation or x86-64 execution. Files unchanged; no build artifacts created.

