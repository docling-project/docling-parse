# External check: the fix-up after the packaging review of docling-pdf

You are an independent reviewer. Work **read-only** in this repository (the current directory). Do not modify,
create or delete any file and do not build in the checkout. Your final answer is the review; the harness saves it.

## Context
The packaging step of docling-pdf (decisions `docs/plans/LEDGER.md` L327–L351) was reviewed in
`docs/plans/review/packaging-external-review-codex.md` (prompt beside it). The findings were validated in
`docs/plans/review/packaging-external-review-validation.md`: finding 1 judged WRONG with a reproduction, findings 2
and 3 fixed, finding 4 moved to the backlog (B153).

## What to check
The fix-up commit **`2062475`** (`git show 2062475`): `CMakeLists.txt` (the resources install destination in one
variable, passed to the install test as `RESOURCESDIR`), `tests/install/check_install.cmake`, `MANIFEST.in`
(`include docs/licenses.md`). Check:
1. Does it fix findings 2 and 3 completely, for every layout the CMake code supports (the default
   `share/docling-pdf`, resources beside the library when the library folder is not one level below the prefix,
   a custom `CMAKE_INSTALL_DATADIR`), and on Windows (`bin` vs `lib`)?
2. Did it introduce a regression: is `dpdf_resources_destination` defined on every path where it is used (e.g.
   when the resources are not installed, or when `DOCLING_PDF_BUILD_C_API` is on but the install block is skipped),
   and does the test still fail when the resources are missing?
3. Is the validation's judgement of finding 1 (pkg-config with a space in the prefix) right? Check the generated
   `.pc` template and how pkgconf and freedesktop pkg-config expand `${pcfiledir}`.

Give a verdict (APPROVE, APPROVE WITH CHANGES, REQUEST CHANGES) and findings with severity, introduced or not,
file:line, a failure scenario and the smallest fix. Keep it short; no new features.
