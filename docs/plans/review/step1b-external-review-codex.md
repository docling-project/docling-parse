Verdict: **APPROVE WITH CHANGES**.

1. **Should-fix — The two-document helper accepts missing results.**  
   Evidence: [tests/test_regression_parse.py:850](<repo>/tests/test_regression_parse.py:850), especially line 858.

   `_pages_of_two_loads` derives the expected page range from `len(pages[key])`, the number of results received. An empty dictionary passes; a contiguous prefix also passes. Consequently, `test_load_from_bytesio_lazy` passes when both loads produce zero results, and the other callers can accept incomplete output. This weakens the port’s page-count/full-document checks.

   **Fix:** capture `parser.page_count(key)` for each loaded key before unloading, then assert that each result dictionary contains exactly `1..page_count`. Keep the existing cross-document comparisons.

2. **Minor — The README advertises an unavailable CLI. Pre-existing, non-blocking.**  
   Evidence: [README.md:147](<repo>/README.md:147).

   Neither packaging declaration registers `docling-parse`; `eed5080` removed that entry point. Following this example after installation fails.

   **Fix:** delete the “Use the CLI” block. This can accompany the planned step 2a README cleanup.

What I checked and found correct:

- **Removal and retention:** both requested ranges implement the facade/cache/visualization deletion. Searches across live source, tests, scripts, build files, packaging, CI and user docs found no surviving facade caller or deleted-file reference. The thread-safe buffer/factory, `has_tasks`/`get_task`, system dependency switches and §12.3 items remain.
- **Test integrity:** I read the port and deletion diffs, including bitmap materialization order, content levels, outline destinations and rotation, structure coordinates, damaged-page handling, logging and failed-load cleanup. Apart from finding 1, the changes preserve the relevant assertions or remove checks specific to deleted capabilities. The widget and repaired-page tests retain their threaded assertions.
- **Deleted-test accounting:** the saved ID lists independently confirm **27 removed IDs and one replacement ID**, giving **1324 → 1298 collected**. Their classification matches the actual deleted bodies and surviving counterparts. Passed counts reconcile as `1308 − 27 + 1 − 1 newly skipped = 1281`; failures remain 2 and skips become 15.
- **Groundtruth:** the writer uses the threaded parser while retaining the serialization/comparison body, configuration, paths and page restrictions. The threaded parity gate is unchanged. I independently compared the two saved writer output directories: **4084 files each, byte-identical**. The saved baseline/final manifests also match across **8111 dataset files**.
- **Native changes:** the thread-safe factory and buffer implementation are unchanged. Both C++ ports use the correct factory/decode sequence; the memory probe preserves word/line creation. No dangling cache declarations or facade registrations remain.
- **Timing caveat:** `decode_document` remains a hierarchy/display parent consumed by `run_scaling`; `PREFIX_DECODE_PAGE` has no remaining producer or measurement reader. The separate `"decode_page"` timer still has a producer. I found no new consumer failure.

Not checked: no builds, tests or writer runs were executed; I inspected existing logs/artifacts and did not recompute current dataset hashes.  
Risk: finding 1 leaves these ported tests vulnerable to false passes on missing page results until corrected.