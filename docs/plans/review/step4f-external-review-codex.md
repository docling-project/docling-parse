**REQUEST CHANGES**

1. **[P2] Rebased Python silently truncates PDF text at NUL.** [docling_pdf.hpp:2078](<repo>/include/docling_pdf.hpp:2078), also [outline titles:1971](<repo>/include/docling_pdf.hpp:1971).  
   In-memory comparison against `ded4b06`: a text-field value `"before\0after"` previously round-tripped intact; it now becomes `"before"`. Titles, tooltips, metadata and drawn text have the same problem. The SDK passes `.c_str()` without lengths or rejection. **Introduced by 4f.6a’s rebase; typed inputs added in 4f.2. Blocking: silent data corruption, L42.**  
   **Fix:** carry explicit lengths for PDF text across the C ABI, using the existing data/size pattern, and add public Python round-trip coverage.

2. **[P2] Form-field entry points allocate before entering their exception guard.** [docling_pdf.cpp:3703](<repo>/src/capi/docling_pdf.cpp:3703), [helper:3626](<repo>/src/capi/docling_pdf.cpp:3626).  
   All five field-add functions construct `nlohmann::json` and convert their callback to `std::function` before `add_field()` enters `guarded()`. Allocation failure therefore escapes the C ABI instead of returning `INTERNAL`. Moving helpers outside `extern "C"` does not cover this path; [MSVC `/EHsc` assumes C-linkage calls cannot throw](https://learn.microsoft.com/en-us/cpp/build/reference/eh-exception-handling-model?view=msvc-170). **Introduced by 4f.2. Blocking: violates the exception-boundary contract. Source-confirmed; allocation failure was not injected.**  
   **Fix:** pass the kind as a string literal, construct JSON inside the guard, and make the existing helper accept the callback without allocating a `std::function`.

3. **[P2] TOC conversion still violates F6’s validation order.** [_pdf_document.py:1205](<repo>/docling_pdf/_pdf_document.py:1205).  
   With one bookmark, `add_table_of_contents(max_depth=-1, page_size=(100,))` previously returned `[]`; it now raises `ValueError`. The recovery checks the unfiltered outline, although filtering leaves no entries. Some conversion errors also escape for an entirely empty outline. **Introduced by 4f.6a; incompletely repaired in 4f.7. Non-blocking compatibility regression; fix now under L42.**  
   **Fix:** determine whether any entries survive before converting layout arguments. Add the filtered-empty case to the existing F6 test.

4. **[P2] Windows dangling links contradict the promised path semantics.** [write_path.h:118](<repo>/src/capi/write_path.h:118), [spec.md:1266](<repo>/docs/api/spec.md:1266).  
   The documented D4 shortcut refuses a dangling symbolic link; L112 and the published spec require creating its target. The Windows tests exclude this case. **Introduced by 4f.3. Non-blocking safe refusal, but an unaccepted compatibility deviation. Source-confirmed; not replayed on Windows.**  
   **Fix:** resolve dangling link targets before checking the final target, and cover that case on Windows.

5. **[P3] The JSON Schema accepts dictionaries the converter rejects.** [pdf-dictionary.v1.schema.json:23](<repo>/docs/api/schemas/pdf-dictionary.v1.schema.json:23).  
   `{"Direction": "/"}` passes `Draft202012Validator` but produces native `InvalidArgumentError`: an empty PDF name. The restriction appears only in prose. **Introduced by 4f.2. Non-blocking schema defect.**  
   **Fix:** reject `"/"` in name-valued positions while preserving it directly under text keys; test both cases.

Validation: 261 non-writing 4f Python rows passed; 34 compat tests passed, including signatures and the public-API gate. All 14 stringprep tables matched Python; C and Rust declarations matched at 197 functions.

Not checked: builds, filesystem-writing tests, full suite, sanitizers or cross-platform execution. Existing binaries were used; the worktree remained unchanged.

