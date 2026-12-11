1. **BLOCKER — introduced by the CLI step; incompletely fixed — `app/docling_pdf_cli.cpp:1115`. Batch render can still overwrite another input.**

   The new destination check protects only `in.path`, the PDF whose page is being rendered. The batch preflight still matches output stems using ASCII-only folding (`app/docling_pdf_cli.cpp:1062`).

   On a case-insensitive filesystem, supply distinct inputs `d1/ä.pdf` and `d2/victim.pdf`, with `out/Ä-1.png -> ../d2/victim.pdf`. Running `render d1/ä.pdf d2/victim.pdf --pages 1 -o out` skips that link during preflight. The subsequent check compares its destination only against `d1/ä.pdf`, then `FileSink` follows the link and replaces `victim.pdf` with PNG bytes. No `--in-place` is required. This is established by tracing the code; I did not run the destructive reproduction.

   **Smallest fix:** check each actual render destination against the whole batch’s input index. Extend the Unicode-link regression to point at a *different* batch input, and assert that both PDFs remain unchanged. The current test links each output to its own input only.

2. **MAJOR — introduced by the fix-up — `app/docling_pdf_cli.cpp:604`, `app/cli/tables.h:245`. `--fields page_number` produces malformed output.**

   Removing `page_number` leaves an empty field list, but `put_page_rows()` still unconditionally emits a separator. Confirmed with the existing macOS binary:

   ```text
   table tests/conformance/pages.pdf --kind word_cells --fields page_number --file-type jsonl
   ```

   exits **0** and emits rows such as `{"page_number":1,}`, which a JSON parser rejects. TSV emits `page_number\n1\t\n…`: the header has one column and each data row has two.

   Both single-file and batch use this serializer. The new regression checks only the TSV header (`tests/test_unit_cli.py:236`), so it misses both failures.

   **Smallest fix:** emit the separator only when additional fields exist. Test every TSV row’s column count and parse every JSON line, including the batch route.

3. **MINOR — CLI-step omission still present after the fix-up — `app/docling_pdf_cli.cpp:1595`, `app/docling_pdf_cli.cpp:1629`. L297’s non-regular-target policy does not reach the edits.**

   `FileSink` now returns **20** with the requested `-o -` guidance. All three edits bypass it and retain the library’s **12** refusal. Confirmed for `append`, `remove-page` and `remove-encryption` with `-o /dev/null`:

   ```text
   docling-pdf: write: PDF output target is not a regular file: /dev/null
   ```

   The target is protected, but the status and message do not satisfy the stated CLI policy. The library’s refusal itself is pre-existing; the gap is at the CLI boundary.

   **Smallest fix:** apply L297’s destination validation to edit outputs and add a regression for all three commands. Ensure any stdout guidance respects the edits’ existing refusal of `-o -`.

The validated findings close as follows:

| Original finding | Result | Regression coverage |
|---|---|---|
| 1: input replacement through case variants | **Partial**; finding 1 above | Own-input render cases exist; different-input batch case is missing |
| 2: two outputs resolving to one destination | Fixed on the reviewed path | Native duplicate-commit test; Python link and NFC/NFD cases |
| 3: lost writer exception on batch stop | Fixed for the identified path | Native `stop()` rethrow test; batch wiring checked by reading |
| 4: predictable temporary names | Validated predictability issue fixed | No regression test; checked by reading |
| 5: partial thread startup abort | Fixed by joining started workers | No startup-failure test; checked by reading |
| 6: partially parsed floating-point values | Fixed for all four options | Malformed-value cases passed |
| 7: late edit-output syntax validation | Fixed for all three edits | Missing/locked-input cases passed |
| 8: multiline diagnostics from control characters | Fixed in the central renderer | Escaping cases passed |
| (a): non-regular output targets | **Partial**; finding 3 above | FIFO/device test covers reads, not edits |
| (d): accepting `page_number` | **Partial**, with a new serialization regression | Current test misses malformed data rows |

The commit lock serializes duplicate-output checks and renames; duplicate refusal discards its temporary file. The changed pool shutdown joins workers before their captured data is destroyed. I found no additional race, deadlock or lifetime regression by reading these changes.

**README:** the shown text, numeric table values, JSON lines, word counts, geometry, version and diagnostics matched the existing macOS binary using the stated fixtures. The experimental note remains. Options and output naming agree with the code and help. I found no private paths, machine names or personal data in the refresh; `secret` is the public test fixture’s password. The guide does not show or promise acceptance of `-o /dev/null`. The shown combined page count of four assumes `pdfs/a.pdf` has one page, which the setup does not state.

**Verdict: REQUEST CHANGES.**

All **108 existing test cases that can run without writing files passed**. Additional probes confirmed explicit `-o -` equality for the printing commands and first-failure input ordering in batches where every input failed to load.

No files were created, modified or deleted. File-producing tests, destructive reproductions, edits to regular files, `--in-place`, and batch/single-file output-file comparisons were not rerun. Builds, fault injection, sanitizers, fresh installations and Linux execution were not performed. Windows was reviewed by reading only, as required by L293.

