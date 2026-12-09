**REQUEST CHANGES.**

The consolidation follows the intended design, but two introduced correctness problems and one incomplete D5 change need fixing. Findings 1–5 belong in this part; finding 6 is pre-existing privacy debt.

Line references below use the current checkout; the cited editor code is present in `70b5b17..4f08205`.

1. **P1 blocking — `open(Source)` does not retain its source across the GIL release. Classification: introduced.**

   Evidence: `src/python/native.cpp:1440–1445`; compare the constructor’s retained copy at `src/python/native.cpp:1429–1432`.

   `_reopen` releases the GIL while borrowing the caller’s mutable `Source` wrapper. Another Python thread can close that wrapper during the native open. Unlike the constructor, this route has no retained local source protecting the native handle and its password alternatives.

   Reproduced five times with an encrypted document and a wrong password: closing the source during construction still produced `PasswordError`; closing it during `open(source)` produced `ClosedError` every time. The probe retained an additional source copy to avoid freeing native storage. Without that protection, the borrowed native handle can be freed while it is being used. I did not induce a crash.

   **Fix:** copy `source` into a local `dp::Source` before releasing the GIL and open from that copy. Add a regression test for `open(Source)` racing `Source.close()`.

2. **P2 should fix — shim append accepts a foreign editor view and silently copies the wrong page. Classification: introduced.**

   Evidence: `docling_pdf/compat/pypdf/_compat.py:563–567` and `:573–574`.

   For a native editor view, the code assigns `owner = editor` rather than validating its actual document. It then reads `view.page_no` without checking that the view belongs to the supplied source.

   Reproduced:

   ```python
   target.append(source, pages=[other.get_page(1)])
   ```

   This copies page 1 from `source`, ignoring the foreign view’s document. Docling-parse 7.28.0 raises `PdfStaleHandleError` and leaves the target empty. A view retained across `source.open(...)` has the same problem.

   **Fix:** resolve and recheck selected views through `editor.get_page_no(page=view)`, translating a foreign-document `InvalidArgumentError` to `StaleHandleError`. Keep both the initial identity check and the final selection recheck. Test foreign views and views taken before reopening the source.

3. **P2 should fix — the leading TOC page number remains keyword-only. Classification: introduced, incomplete D5 implementation.**

   Evidence: `docling_pdf/pdf_editor.py:307–313`, `src/python/native.cpp:1909`, `docling_pdf/_native.pyi:2245`; required by `docs/api/spec.md:344–346`.

   `editor.add_table_of_contents(1)` raises `TypeError`. Its native binding also keeps `before_page_no` keyword-only. An AST check of the stub found this as the remaining editor method whose leading page-number parameter violates the documented rule.

   **Fix:** expose `before_page_no=1` before `*` in the Python convenience, move the native `nb::kw_only()` after that argument, regenerate the stub, and test positional and keyword calls.

4. **P3 minor — several guides and spec statements still describe removed editor conveniences. Classification: introduced.**

   Concrete examples:

   - `docs/editing/annotations-and-attachments.md:86` passes attachment data as `str`; the public editor now raises `TypeError`.
   - `docs/editing/pages.md:98–99` promises editor insertion from Reader/Writer page handles; those handles now raise `TypeError`.
   - `docs/editing/output-and-encryption.md:136–137` describes editor `is_encrypted` and `encryption` properties, which no longer exist.
   - `docs/api/spec.md:1325` still describes Python’s typed `bboxes`; the public editor now returns JSON containing `rects`.

   **Fix:** use bytes in the attachment example, describe native editor views for insertion, point encryption inspection to `info().encryption`, and remove the obsolete `bboxes` statement. These are documentation corrections; restoring the removed conveniences is unnecessary.

5. **P3 minor — the GIL regression test’s child program references an undefined `dp`. Classification: introduced.**

   Evidence: `tests/test_unit_pdf_editor_safety.py:344` and `:353`.

   The child imports only `PdfEditor` but catches `dp.Error`. When the FIFO supplies EOF, the expected load failure becomes an unhandled `NameError` in the loader thread. A thread exception does not make the subprocess exit unsuccessfully, so `check=True` misses it.

   I reproduced the `NameError` by executing the extracted loader function with an editor that raises `DamagedError`.

   **Fix:** import `docling_pdf as dp` inside the child program and assert that the loader completed through the expected exception handler.

6. **P2 should fix — the whole tracked tree still contains concrete private paths. Classification: pre-existing; backlog, not introduced by this half.**

   Evidence: `.plans/completed/fix-runtime-errors.md:19`, `:161`, and `.plans/completed/render-scaling-iteration-plan.md:101`.

   These archived files contain concrete home-directory paths; other archived reports contain prohibited private temporary paths. The same locations exist at both `70b5b17` and `4f08205`. The editor-range additions and commit messages did not introduce such paths.

   **Fix:** sanitize the historical tracked documentation and provenance separately, preserving benchmark values and output evidence.

The remaining review checks were satisfactory within the validation limits:

- The four deleted tests have recorded reasons consistent with the approved shape changes. Migrated output assertions and fixtures were retained; no reference-data adjustment or new skip was found in this half.
- Source/password probes passed **48 combinations** across construction, reopening and append, using AES-256 and RC4 fixtures and all eight source forms.
- Stream ownership and in-memory `write()` equality with `to_bytes()` passed. The Pillow import retains its existing conversion code and copies prepared samples into native pictures.
- No parser implementation changes were found beyond comments. `_reopen` is appropriately a private Python convenience; it does not require a new C, C++ or Rust API.
- Keeping old views readable after `open()` is acceptable: it matches retained native-handle semantics and is documented. Their use as selections for the replacement document must still be rejected, as finding 2 explains.
- The editor-half backlog candidates can remain deferred. In particular, 7.28.0 also refuses `set_need_appearances_writer()` without a form.

I ran the 12 editor, shim, form, output and native-conformance test files through an in-memory pytest invocation with `PYTHONDONTWRITEBYTECODE=1`, `--capture=sys` and `-p no:cacheprovider`: **1,512 passed; 47 filesystem-writing or subprocess cases were deselected for this read-only session**. I also replayed 74 D2 probe calls against installed 7.28.0, ran the independent probes above, checked deletions and privacy, and ran `git diff --check`. The deeper destination comparisons exposed differences already documented before this half under L114, not new editor regressions.

The in-tree extension was stale, so successful probes loaded the existing native module from `/tmp/step5c2/pkg-tip` without copying files. The repository remained clean; no files were created, modified or deleted.

Not checked: a fresh exact-half build, full corpus parity, filesystem-output tests, sanitizers, CI, Linux or Windows. The source-lifetime race and silent wrong-page append remain the material risks.

