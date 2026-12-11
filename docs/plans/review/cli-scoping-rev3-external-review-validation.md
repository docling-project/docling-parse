# CLI scoping rev 3: validation of the external review

The review: `cli-scoping-rev3-external-review-codex.md` (Codex, read-only, of `git diff 19a712c b8ed538` on
`cli-scoping.md`; verdict REWORK, 7 MAJOR and 2 MINOR findings). Each finding was checked against the tree at
`b8ed538`, trusting neither side. Ratings: LEGITIMATE, LEGITIMATE-MINOR, OVER-CAUTIOUS, WRONG, NOISE. All findings
are **introduced** by rev 3 (the batch mode, §2.6), none pre-existing or upstream. Result: **7 LEGITIMATE, 2
LEGITIMATE-MINOR; parts of 7 and 8 over-cautious; none wrong or noise.** No instruction addressed to the host
appeared in the review. Rev 4 of the scoping answers each; one finding needed the owner (Q148).

| # | Finding | Checked | Rating | Rev 4 |
|---|---|---|---|---|
| 1 | One invalid page selection rejects the whole shared run | true: `dpdf_run_create` resolves every request and fails the run on a page beyond its document (`src/capi/docling_pdf.cpp:1841-1847`; spec §6.1 `dpdf_request_set_pages` row, §6.2 `dpdf_run_create` row) | LEGITIMATE | §2.6 *Options*: the CLI resolves `--pages` per loaded file; an invalid or empty selection fails that file (`invalid_argument`); no run without a valid request |
| 2 | Groups cannot hold a file larger than the page cap; pages do not bound source bytes | true: `Source.from_file` reads the whole file (spec §4); `max_pending_results` excludes caller-held memory (spec §6.2) | LEGITIMATE | §2.6: groups bounded by pages and by summed file size; an oversized file is its own group, run in slices on one parser, unloaded after its last slice; `Source` released after load |
| 3 | The writer queue does not bound page-ordered output; writers blocking on order can stall | true: §1.7's order rule was written for stdout; files of `text`, `table`, `page`, `geometry` need page order too | LEGITIMATE | §2.6: writers never wait; a per-file assembler appends in page order (failed pages count as done); held output bounded by two groups; rename after the last page, across slices |
| 4 | Recursive discovery has no policy for links, cycles, duplicates, an output folder inside an input | true: rev 3 is silent | LEGITIMATE | §2.6: the list is complete first; folder links not followed; duplicates by file identity refused; `-o` inside an input folder refused; root names defined; outputs checked against the whole list |
| 5 | No contract for a failed run, a fatal run, a write or rename failure mid-batch | true: rev 3 covers load and page failures only; a fatal run drops undelivered results of every document in it | LEGITIMATE (the recovery detail asked for is more than needed) | §2.6 *Failures*: such a failure stops the batch; cancel, drain, join writers, remove unfinished temporary files, keep finished ones; ranked by input order then page |
| 6 | Byte-for-byte equality cannot hold for the `timings` table | true: its values are measured durations (spec §8.6); two single-file runs differ too | LEGITIMATE; an owner rule (Q146 (d)) | **Q148** (owner): the timing values are exempt, their rows and steps match; nothing stripped or faked |
| 7 | Performance claims need qualification; writers can oversubscribe; workers are made per run | true: workers are created per run (`src/engine/docling_threaded_base.h:580`), caches per worker (`src/engine/docling_threaded_parser.h:51`) | LEGITIMATE-MINOR; the extra "reused single parser" baseline is OVER-CAUTIOUS (L40: the shell loop is the comparison the owner's goal needs) | §2.6: hand-over when loading is ready; writers budgeted with the parser threads; memory measured beside time; the per-run worker cost named |
| 8 | §5 does not test the scheduler's boundaries | true for multi-group, oversized, partial password, links, duplicates, write failure | LEGITIMATE in part; fault injection into writers, delayed early pages and forced completion orders are OVER-CAUTIOUS (L40; ordering is proven by byte equality across groups) | §5: the boundary cases added |
| 9 | A1/A2 lack a shared interface; "positionals are files only" left over; placement | true for the interface and §1.2; placement is in L281 (Q134) and HOST-PROMPT, not needed in the scoping | LEGITIMATE-MINOR | §6: A1 builds the per-file writer A2 reuses; §1.2 says paths |

Fix-up: rev 4 of `cli-scoping.md`, by the host (a scoping text change; no code). Next: one read-only Codex check of
rev 4's changes (rule 4).
