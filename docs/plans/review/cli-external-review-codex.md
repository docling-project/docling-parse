1. **BLOCKER — introduced — `app/docling_pdf_cli.cpp:836`: case-sensitive preflight can allow replacement of the input PDF.**  
   On a case-insensitive filesystem, let `out/REPORT-1.png` be a symlink to `report.pdf`. Running `render report.pdf -o out` skips that entry because `starts_with("report-")` compares bytes. The generated `out/report-1.png` nevertheless resolves to the symlink; `FileSink` follows it and renames the PNG over `report.pdf`, without `--in-place`. `images` has the same problem. Case-insensitive lookup was confirmed here; the destructive write was not attempted.  
   **Smallest fix:** make the preflight account for filesystem case/normalization equivalence, and check each actual destination against the input before opening its sink. Add differently cased symlink cases to `test_render_refusals`.

2. **MAJOR — introduced — `app/docling_pdf_cli.cpp:1007`: batch output collisions are checked by spelling, not resolved destination.**  
   Suppose `out/a.txt` and `out/b.txt` both symlink to `shared.txt`. `text a.pdf b.pdf -o out` accepts the distinct stems, and the input-alias check finds neither destination to be an input. Both `FileSink`s resolve to `shared.txt`; the last rename wins, losing one result. Symlinked output directories can cause the same collision. This breaks §2.6’s refusal rule and byte equality guarantee.  
   **Smallest fix:** index resolved output destinations, including existing filename and directory symlinks, and reject duplicate destinations before writing.

3. **MAJOR — introduced — `app/docling_pdf_cli.cpp:1204`, `app/docling_pdf_cli.cpp:1215`: a writer failure can produce exit status 0.**  
   A non-`dp::Error` exception during serialization—for example `std::bad_alloc` while constructing PNG or JSON bytes—stops the window and is saved by `WriterPool`. If the reader observes `pool.failed()`, or its next admission returns false, it throws `Stopped`. That catch skips `pool.finish()`, the only operation that rethrows the saved exception. The destructor joins workers but discards their error. With no earlier recorded failure, unfinished outputs disappear and the batch returns 0 without a diagnostic.  
   **Smallest fix:** retrieve and classify the saved worker exception on every shutdown path, retaining its input identity before selecting the final status.

4. **MAJOR — introduced — `app/cli/output.h:114`: temporary files are opened with truncation without exclusive creation.**  
   The temporary pathname uses a predictable Mersenne Twister generator, and `ofstream::open` follows an existing symlink. Another process with write access to the output directory can observe generated names, predict a subsequent name and plant a symlink to an input or another writable victim. Opening that temporary file truncates the victim before rename or cleanup; the output-is-input checks never examine this internal pathname.  
   **Smallest fix:** create temporary files atomically and exclusively, retry collisions, and write through the retained handle. Use a platform temporary-file primitive rather than a truncating pathname open.

5. **MAJOR — introduced — `app/cli/output.h:352`: partial writer-thread startup failure terminates the process.**  
   If one worker starts and a later `std::thread` construction throws because system resources are exhausted, construction of `WriterPool` unwinds. Its destructor does not run; destruction of the already joinable threads calls `std::terminate`. The CLI aborts instead of reporting a `dpdf_status`.  
   **Smallest fix:** catch exceptions around worker creation, signal shutdown, join every successfully started worker, then rethrow.

6. **MINOR — introduced — `app/docling_pdf_cli.cpp:233`, `app/docling_pdf_cli.cpp:788`: scalar floating-point options accept trailing garbage.**  
   Confirmed: `text tests/conformance/pages.pdf --min-visible-clip-extent 0.1oops` succeeds with status 0. cxxopts’ stream conversion consumes the numeric prefix without checking the remaining characters. The same parsing accepts `--scale 1,5` as scale 1, silently producing different dimensions instead of rejecting malformed syntax.  
   **Smallest fix:** parse scalar doubles with the existing `from_chars` approach and require complete consumption. Apply it to every floating-point option.

7. **MINOR — introduced — `app/docling_pdf_cli.cpp:1574`: edit-output syntax is validated after opening and editing the document.**  
   Confirmed: `remove-encryption missing.pdf --object-streams bogus -o out.pdf` returns `io`/4; the same malformed option against a locked input returns `password`/1. Conflicting output switches have the same ordering problem. §1.8 requires malformed CLI syntax to return 20 before opening inputs.  
   **Smallest fix:** parse and validate output options before `open_editor`, then apply the resulting values when writing.

8. **MINOR — introduced — `app/docling_pdf_cli.cpp:79`: unescaped values break the one-line diagnostic contract.**  
   Confirmed: a `--mode` value containing a newline produces multiple stderr lines. A filename containing newline or terminal control characters can similarly forge diagnostic records or alter terminal output.  
   **Smallest fix:** escape control characters in the central diagnostic renderer, including the API message and appended filename.

9. **MINOR — introduced — `docs/plans/review/cli-q147-probe.md:7`: the tracked probe retains a machine identifier.**  
   The VM host label appears here and again at lines 26, 64 and 86. Publishing this tracked document discloses that identifier, contrary to the review’s explicit privacy rule.  
   **Smallest fix:** replace those occurrences with “the Windows VM.” The added-line scan across the commit range found no actual home/private/session paths or credential-form matches.

**Overall verdict: REQUEST CHANGES.**

The command set, API naming, experimental designation, encrypted-input refusal and packaging structure otherwise follow the scope and owner decisions. The `near` rename is appropriately narrow. The documented no-page discrepancy was subsequently corrected under L287; it is not an outstanding finding.

Using existing macOS binaries, **106 stdout-only test cases passed**, including Python API comparisons for text, tables, NaN fields, geometry, document info, page JSON and image listings. Four additional console-wrapper comparisons preserved exact status, stdout and stderr, including statuses 1 and 4. The existing native install worked with the resources environment variable unset; its relative run path and the retained macOS/Linux wheel layouts matched Q147.

The committed tests substantiate the ordinary output comparisons, edit digests, common refusals and synthetic writer ordering. They do **not** cover the failure scenarios above. In particular, the synthetic pool failure test explicitly calls `finish()`, so it misses finding 3. There is also no committed test forcing the 64 MiB grouping boundary, checking PNG size arithmetic at its limits, or exercising empty/NUL/invalid-UTF-8 password files. The entry-point test checks only a positive failure status and does not compare failure stderr.

No files were changed. File-writing tests, edits, destructive reproducers, builds, sanitizer runs, fresh installations and Linux execution were not rerun.

Windows was reviewed by reading only, as L293 requires. Its deferred run must cover compilation and delay loading; the repaired wheel directly and through the console script; a machine without the VC++ runtime; Unicode arguments; binary stdout; exact status and stream forwarding; replacement of existing outputs and in-place inputs; link identity checks; failure cleanup; and native resource discovery.

