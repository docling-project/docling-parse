Verdict: **REQUEST CHANGES**

The packaging changes largely match L37–L39. Three issues remain in the qpdf compatibility path; one still permits memory exhaustion.

1. **Blocking — outline cycles remain unbounded at the depth limit.** [src/parse/qpdf/outline_helper.h:24](<repo>/src/parse/qpdf/outline_helper.h:24)

   The pre-scan stops before examining sibling lists at depth 51. In qpdf 11.8, a depth-50 outline item still walks its children’s `/Next` list: only each child’s constructor returns early at depth 51.

   A chain of 50 outline items whose final `/First` points to a depth-51 item with `/Next` pointing to itself therefore bypasses the sanitizer. qpdf repeatedly appends children until memory is exhausted. I confirmed this boundary mismatch against the locally available qpdf 11.8 source and a bounded traversal model.

   **Fix:** check the depth-51 sibling list too, without expanding or marking those children as expanded. Add a subprocess regression with a timeout for this boundary case. Fix in **2e**.

2. **Should-fix — returning the named helper can leave dangling references.** [src/parse/qpdf/outline_helper.h:72](<repo>/src/parse/qpdf/outline_helper.h:72)

   qpdf’s outline items retain a `QPDFOutlineDocumentHelper&` referencing the helper constructed here. Returning the named local relies on optional named return value optimization. If elision is disabled, copying the helper preserves references to the destroyed local; resolving an outline’s named destination then accesses that dangling reference.

   **Fix:** replace the local declaration and return with `return QPDFOutlineDocumentHelper(qpdf);`. C++20 guarantees direct construction of the returned object, and the restoration guard still runs afterward. Validate a named-destination outline with optional elision disabled. Fix in **2e**.

3. **Should-fix — damaged-file skips also mask bundled-qpdf regressions.** [tests/test_unit_damaged_pages.py:95](<repo>/tests/test_unit_damaged_pages.py:95)

   The skip checks only an error-message substring. It does not require qpdf 11, and the shared helper also serves intact and otherwise recoverable fixtures. A qpdf 12 regression producing “unable to find trailer dictionary” consequently becomes a skip.

   I exercised the isolated helper with that load error and no qpdf-11 marker: it skipped.

   **Fix:** require `DOCLING_PDF_TEST_SYSTEM_QPDF=11` and limit the exception to fixtures intentionally truncated before their trailer. Intact fixtures must continue to fail on load errors. Fix in **2e**.

The remaining checks produced no additional findings:

- The nine switches default to bundled, preserve explicit overrides, and use the documented version floors. Blend2D/asmjit and JBIG2 remain bundled. Windows zlib is externally supplied through the downloaded static zlib-ng archive; “always system” does not mean shared OS linkage on Windows.
- All eight outline-helper construction sites use the wrapper. qpdf 12 provides its own sibling-cycle detection. The destination and appearance compatibility changes match the qpdf 11 behavior.
- L38 restricts the exception to the two basenames and their exact extra URI/count. Isolated checks rejected missing, wrong, and duplicate extra links; existing hyperlink comparisons remain active.
- `CIBW_BEFORE_BUILD_WINDOWS` installs delvewheel in the environment used for repair. Moving it to `BEFORE_ALL` would be incorrect. The amd64 CI runner also avoids the VM’s cross-architecture DLL-search situation. [cibuildwheel documentation](https://cibuildwheel.pypa.io/en/stable/options/#before-build)
- The SDDL descriptor retains a protected DACL containing one full-access allow entry for the current user SID. I found no access broadening. [Descriptor format](https://learn.microsoft.com/en-us/windows/win32/secauthz/security-descriptor-string-format), [ACE format](https://learn.microsoft.com/en-us/windows/win32/secauthz/ace-strings)
- The Windows path correction, platform skips, CRT fixes, and DLL relocation test are consistent with their stated purposes. No additional static defect emerged in the CentOS job or bundled macOS/Linux paths.

Not checked: native execution or full suites; this review performed source inspection and in-memory checks only, with no file changes.
Risk: the depth-51 outline case remains a denial-of-service path on qpdf 11.

