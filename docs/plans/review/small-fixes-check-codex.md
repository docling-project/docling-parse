What this change does: corrects CLI wording, the MSVC build comment and benchmark links, and adds readable Python `Rect` output.

1. **MINOR — `CMakeLists.txt:353`: stale version wording remains.**  
   The CLI build comment still says “experimental in v1”. A case-insensitive search of tracked files outside `docs/plans/` finds this single remaining occurrence. It predates this commit; no help text, tests or published docs retain it.  
   **Suggested fix:** change the comment to “experimental”.

The four fixes otherwise check out:

- **CLI:** top-level help and all ten command help screens contain “Experimental:” without “in v1”.
- **CMake:** the revised comment is correct for Visual Studio. With no configuration specified, its generator passes `/p:Configuration=Debug`; restricting available configurations to Release does not select Release automatically. The unavailable Debug configuration therefore fails. Verified against [CMake’s generator source](https://github.com/Kitware/CMake/blob/v4.2.0/Source/cmGlobalVisualStudio10Generator.cxx#L1165-L1166) and [MSBuild’s missing-configuration diagnostic](https://learn.microsoft.com/en-us/visualstudio/msbuild/errors/msb8013?view=vs-2022), without executing Windows.
- **Links:** both headings exist locally at `scripts/benchmarking/README.md:30` and `:535`, and at the linked public destination: [editing](https://github.com/docling-project/docling-parse/blob/main/scripts/benchmarking/README.md#editing-benchmark), [quality](https://github.com/docling-project/docling-parse/blob/main/scripts/benchmarking/README.md#quality-benchmarking).
- **Repr and stub:** nanobind converts each double to a Python float and calls Python’s `str.format`; `{!r}` therefore uses Python’s float repr. Runtime probes passed for finite values, `nan`, `inf`, `-inf` and `-0.0`. In-memory stub generation with Python 3.15 and nanobind 3.1.0 matched the committed stub byte-for-byte, using the workflow’s options.
- **U1:** this changes observable Python representation behavior, but adds no language-neutral operation or C ABI surface. It is an idiomatic binding convenience, consistent with Rust’s existing `Debug` and explicitly approved by L324.
- **Privacy:** no prohibited disclosure found in the changed files or commit message. The sign-off contains only the owner’s git identity, expressly permitted by L201.

No files were modified.

**Verdict: APPROVE WITH CHANGES.**