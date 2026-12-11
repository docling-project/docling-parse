**APPROVE WITH CHANGES**

1. **[P3] Schema still accepts a dictionary the converter rejects.** `docs/api/schemas/pdf-dictionary.v1.schema.json:16`.  
   Reproduced: `{"Contents\n": "/"}` passes `Draft202012Validator`, but public `set_viewer_preferences` raises `ValueError`. The regex’s `$` also matches before a final newline; the converter requires the exact key. **Introduced by the fix-up; non-blocking.**  
   **Fix:** use an exact end-of-string assertion and add newline-suffixed keys to the schema/converter comparison test.

2. **[P3] §1.5 promises broader NUL refusal and error mapping than implemented.** `docs/api/spec.md:196`; `include/docling_pdf.hpp:1916`; `src/python/native.cpp:1623`; `docling_pdf/_pdf_document.py:595`.  
   Reproduced: XMP text, annotation contents, viewer-preference text and `add_uri` still accept and preserve `"a\0zzz"`. A NUL-containing `get_pages_showing_field` lookup raises `KeyError`, including through compat, rather than either documented exception. **Runtime acceptance predates the fix-up; the blanket specification claim is introduced here. Non-blocking: these paths do not truncate text.**  
   **Fix:** scope §1.5 explicitly to C-string-backed inputs and document the lookup exception. Literal refusal of *every* editor text input would additionally require validation of XMP and decoded dictionary strings before mutation.

3. **[P3] Windows rejection covers name-surrogate reparse points, not every other reparse point.** `src/capi/write_path.h:125`; `docs/api/spec.md:1271`.  
   The guard accepts a regular, single-link file whose reparse tag lacks the name-surrogate bit. Cloud and WOF tags are examples of that distinction. [Microsoft’s tag definitions](https://learn.microsoft.com/en-us/openspecs/windows_protocols/ms-fscc/c8e77b37-3909-4fe6-a4ea-2b9d423b1ee4). **Guard behavior is pre-existing; the broader specification claim is introduced by the fix-up. Non-blocking under L42.**  
   **Fix:** describe rejection of name-surrogate reparse points and directories precisely; blanket reparse-point rejection needs a separate guard change and Windows test.

Validation: **21 targeted tests passed**; the schema comparison ran without skipping. Additional public/compat probes confirmed byte-for-byte unchanged documents after refused C-string edits, including destructive field lookups. Exception guards and the named TOC cases check out; no new wrong-target write mechanism found by inspection.

Not checked: builds, Windows execution, filesystem-writing tests, full suite, Rust 1.75 or allocation-failure injection. Windows conclusions are source-based; no files changed.