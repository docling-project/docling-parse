**Verdict: APPROVE WITH CHANGES.** Both functional fixes are correct. One P3 documentation correction; no P1/P2 findings.

1. **P3 — README promises a script name that the failed-build diagnostic omits. Introduced by `5cd0e2a`.**

   [tests/README.md:150](<repo>/tests/README.md:150) now says startup stops “with a message naming this script” for both missing manifests and manifests recording build errors. The new error at [tests/data_utils.py:77](<repo>/tests/data_utils.py:77) names the folder, error counts and rebuild instruction, but omits `build_docling_pdf_dataset.py`.

   **Concrete fix:** Remove “with a message naming this script” from that README sentence. The documented stopping conditions and builder exit status are otherwise correct.

The remaining scope checks passed:

- **`6b01b79` restores the old count exactly.** At [tests/test_regression_parse.py:142](<repo>/tests/test_regression_parse.py:142), `len(record[kind]["text"])` counts one entry per cell, matching `len(_lines)` at `f746e56~1:tests/test_regression_parse.py:737`. The old exporter emits one list entry per cell without filtering. Stored-export splitting remains unchanged. This commit changes no other behavior in the test.
- **`ad3a348` closes both failure paths.** [build_docling_pdf_dataset.py:203](<repo>/scripts/tools/build_docling_pdf_dataset.py:203) returns 1 for either error collection, propagated through `sys.exit(main())`. The diagnostic manifest is preserved. [tests/data_utils.py:71](<repo>/tests/data_utils.py:71) rejects either collection while accepting the current manifest, which contains zero errors and 8,111 artifact entries.
- **The unit test is sound.** [tests/test_unit_missing_reference.py:45](<repo>/tests/test_unit_missing_reference.py:45) separately covers missing manifest, refused conversion, source revision failure and clean acceptance. Removing either error check makes this test fail.
- The README’s Q14 closure and stale-manifest statements match the ledger and implementation. No additional regression, dead path or actionable over-engineering found. No new acceptance bypass or rejection of a valid builder-produced manifest found.

Validation performed:

- New unit test: **1 passed**, using an in-memory replacement for `tmp_path`, `-B`, disabled plugin autoload and `-p no:cacheprovider`.
- Executed the actual builder entry point with filesystem writes redirected into memory: clean, refused-only, revision-error-only and both-error cases produced exits **0, 1, 1, 1**, respectively. Each resulting manifest was accepted or rejected correctly.
- Directly ran `test_reference_documents_from_filenames(False)`: **466 documents, 1,021 pages passed**. Only diagnostic-path creation was suppressed; reference reads, parsing and assertions remained intact.
- `git diff --check 73bb774 ba1898d` passed. Git remained clean. All **34,250 entries** under `.references/`, `tests/data/` and `.pytest_cache/` retained their type, size and modification time. No files were created, modified or deleted.

Not checked: full suite, fresh on-disk dataset build, CI or other platforms.  
Risk: validation is bounded to the fix-up; the P3 finding requires only a wording correction.