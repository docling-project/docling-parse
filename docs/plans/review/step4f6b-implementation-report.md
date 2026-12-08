# Step 4f.6b implementation report: deletions, pywin32, b18 rewrites, end of 4f.6

## Progress note (for a successor)

- **Status: complete.** Base `4aa0972`; commits `06a0f4e..7776134` plus the commit of this file. Tree clean.
- Nothing is left for 4f.6b. One question for the host/user is open (§6, O1). 4f.7's notes are in §8.

Inputs: `LEDGER.md` L115, L118 (2), L125, L126, L127, L128, L40, L42, L60, L70; `review/step4f6a-implementation-report.md`
§2, §5, §8; `review/step4f-scoping.md` §2, §7 (b18).

**Verdict.** Every approved deletion is done: Q32, Q33, Q34, Q35 (L115) and L125's `write_path` with its helpers and
pywin32. `page_size_of` could go too, because the native `add_images` already checks the page size before it looks at
any picture. Called with no pictures, it checks the size and adds nothing, so `_add_image` now calls it that way before
decoding (§2, Q35). The 8 strict xfails are gone: 2 were deleted with `write_path` (L125), 6 were rewritten, and
4 more internal pins were rewritten too (§3). The parity test's B42 counter is gone (§4). Full suite:
**2353 passed, 2 failed (the 2 known `test_unit_performance_report` ones), 18 skipped of 2373** (§5).
pre-commit on all files: green, mypy included.

No ledger conflict found. No C, C++ or Rust code, compat module, bindings or facades touched. `CHANGELOG.md`
untouched.

---

## 1. Commits

| Commit | What |
|---|---|
| `06a0f4e` | Q32: delete `docling_pdf/_pdf_password.py`; the stringprep script's docstring says it was deleted |
| `9971c82` | Q33: delete `_pdf_syntax`, `_pdf_name`, `_PDF_TEXT_KEYS` |
| `00c7fb7` | Q34: delete `_decode_xmp`, `_declared_xml_encoding`, `_XML_ENCODING`, the opt-in corpus test that compared native `xmp_text` with `_decode_xmp`, and the unused `codecs`/`re` imports |
| `a4f2321` | Q35: delete `_win_ansi`, `_outline_entries`, `_pdf_images.layout`, `PageLayout`, `page_size_of`, `PAGE_SIZES`; the pre-decode page-size check calls the native `add_images(pictures=[], page_size=…)` |
| `ee268d4` | L125 (1): delete `_pdf_output.write_path` and its helpers (`write_all` stays), the `_pdf_output.os` fault-injection tests and the `win32security` DACL test |
| `b1ed340` | L125 (2): remove pywin32 from `pyproject.toml` and `uv.lock` |
| `5ecaf28` | b18: rewrite the tests that pinned pybind11 internals |
| `7776134` | L118 (2): the parity test's B42 counter goes |
| (last) | this report |

12 files, +32/−790 before this report. Nothing under `src/`, `include/`, `rust/`, `docling_pdf/compat/`.

## 2. Deletions, with grep evidence

Each deletion was made only after `git grep` over `*.py`/`*.pyi` showed no remaining user. The directly affected test
files were then run (`DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources uv run --no-sync pytest …`, with the
in-tree modules equal to `/tmp/step3b1/build-py`'s; `cmake --build` there had nothing to do). After the last
commit, `git grep` for the deleted names finds:

| Deletion | Remaining mentions (all comments or origin notes, no code) |
|---|---|
| Q32 `_pdf_password.py` (77 lines) | `scripts/generate_stringprep_tables.py:5,34` (docstring and comment, edited to say "used (deleted in 4f.6b)" and "the former"); C/C++ port comments (`src/capi/pdf_password.h`, `docling_pdf.cpp:1228,3235`), `tests/conformance/editor4f.tsv:5,70`, `docs/api/spec.md:457,1117`, which name it as the origin of the port |
| Q33 `_pdf_syntax`, `_pdf_name`, `_PDF_TEXT_KEYS` | `tests/test_unit_native_editor.py:239` (comment "as legacy's _pdf_syntax"), `tests/cpp/test_pdf_syntax.cpp:4`, `docs/api/spec.md:1131` (origin notes) |
| Q34 `_decode_xmp`, `_declared_xml_encoding`, `_XML_ENCODING` | `docs/api/spec.md:496` (origin note) |
| Q35 `_win_ansi`, `_outline_entries`, `layout`, `PageLayout`, `page_size_of`, `PAGE_SIZES` | `src/capi/docling_pdf.cpp:3802,3925,3987`, `include/docling_pdf.h(pp)`, `rust/docling-pdf/src/editor.rs:192`, `tests/conformance/editor4f.tsv:315`, `docs/api/spec.md:1168` (origin notes). `rust/docling-pdf/tests/conformance.rs:1214` has its own `page_size_of`, a Rust test helper, unrelated |
| L125 (1) `write_path` and `_target_stat`, `_darwin_acl`, `_linux_acl`, `_windows_temporary`, `_windows_acl`, `_create_temporary`, `_set_acl`, `_cleanup_temporary`, `_sync_directory`, `_UNSUPPORTED` | none in Python (`write_path` in `test_unit_native_conformance.py` is the conformance verb, `groundtruth_write_path` an unrelated helper); C/C++ origin notes in `src/capi/write_path.h`, `tests/cpp/test_write_path.cpp` |
| L125 (2) pywin32 | none: no `win32api`, `win32con`, `win32file`, `win32security`, `ntsecuritycon`, `pywintypes` import left; `CHANGELOG.md:865` (generated history) |

Notes per deletion:

- **Q32.** Its only import went in 4f.6a. `scripts/generate_stringprep_tables.py` never imported it (it uses
  `stringprep`); only its docstring said "which `_pdf_password.py` uses today". That docstring changed because the
  deletion made it false.
- **Q34.** `test_regression_native_parity.py::test_native_xmp_text_matches_python_on_the_corpus` (opt-in, 4f.4)
  compared native `xmp_text` with `_decode_xmp` and nothing else, so it went with the helper. Its last run (L122) found
  466 documents, 156 packets and 0 mismatches. Its `XMP_CODECS` set went with it. `test_xmp_round_trip_respects_byte_order_and_xml_encoding`
  still pins the behaviour through the public API.
- **Q35.** `_add_table_of_contents` itself stays. Since 4f.6a it is only the public method's wrapper around the native
  `add_table_of_contents`, and the Python layout L115 named (`:1388-1483` at the scoping base, including
  `_outline_entries`) is what went.
  **`page_size_of` (L127 (2)).** The native `dpdf_editor_add_images` checks the read-only state, the position and the
  page size (`page_size_arg`, the port of `page_size_of`/`PAGE_SIZES`) *before* its picture loop. With
  `count == 0` it returns without touching the engine. I checked this from Python: `is_modified` stays false, and the
  page count does not change. `_add_image` now runs `self._native.add_images(pictures=[], page_size=page_size)` under
  `_native_errors(ValueError)` before `_pdf_images.pictures(image)`. A name in any case, `(w, h)`, a list and bytes
  are accepted as before. An unknown name, a non-finite or non-positive size raises `ValueError` with the same text
  as before. Bite: without that call, `test_nonfinite_dimensions_and_rectangles_are_rejected`
  (`add_image(image=b"", page_size=(100, inf))`) fails, because the decoder runs first. Differences: see §6, O1.
- **L125 (1).** `_pdf_output.py` keeps `write_all` (used by `_pdf_document.write`), 270 → 19 lines. Tests deleted:
  `test_failed_path_write_preserves_existing_file_and_cleans_up[fsync|replace]` (strict xfails; ctest `write_path`'s
  failure hooks cover them, 4f.3) and `test_windows_path_write_preserves_security_descriptor` (`win32security`; ctest
  `write_path`'s DACL/owner test covers it, run on Windows in 4f.3, L121). The mode, owner, symlink, hard-link, macOS
  ACL and Linux ACL tests stay, on the native path.
- **L125 (2).** pywin32 was only a runtime dependency (`pyproject.toml:35`); no dev group listed it. `uv lock`
  reported "Removed pywin32 v312". The lock diff is the `pywin32` package entry and its two references in
  docling-pdf's `dependencies` and `requires-dist`, and nothing else. `pywin32-ctypes` stays, because `keyring` needs
  it. `uv lock --check` passes.

## 3. Tests that pinned pybind11 internals (b18), each with its outcome

| Test | Was | Outcome |
|---|---|---|
| `test_unit_pdf_editor.py::test_reader_has_no_editing_surface` | strict xfail: `hasattr(reader._native, …)` of pybind11 names | the `_native` half deleted (internal only); public half kept (no `append`/`write`/`remove_page`/`add_blank_page` on the reader, no `rotate` on its pages, `del reader.pages[0]` → `TypeError`). Passes |
| `::test_reader_has_no_document_level_editing` | strict xfail, same | `_native` half deleted; the public half (10 names absent on the reader) kept. Passes |
| `::test_reader_cannot_create_content` | strict xfail, same | `_native` half deleted; public half kept. Passes |
| `::test_writer_does_not_expose_editor_only_operations` | passing; `writer._native` lacks `annotations` | that one line deleted (internal); the public checks stay |
| `test_unit_pdf_editor_safety.py::test_insert_handle_is_stale_when_page_moves_before_python_receives_it` | strict xfail: pause proxy with the pybind11 positional signature | rewritten: the proxy takes the native keyword signature. The behaviour (a move between the native insert and Python receiving the handle makes the handle stale; pages 1 and 4 are where expected) needs a seam between the two, which no public call offers, so it still wraps `editor._native` (a docling-pdf attribute, not a pybind11 name). Passes; `inserted.wait(5)` shows the pause ran |
| `::test_blocked_editor_getter_releases_the_gil[is_open\|is_editing]` | strict xfail: pybind11 getters on `editor._native` | rewritten as `test_blocked_editor_open_releases_the_gil[is_modified\|page_count]`: public getters. While `open()` is blocked reading a FIFO, another thread runs (heartbeat), and the getter returns while the open is still blocked (since 4f.6a the source is read in `Source.from_file`, before any editor lock; the old "the getter waits" no longer holds). Passes |
| `test_unit_pdf_output.py::test_failed_path_write_preserves_existing_file_and_cleans_up[fsync\|replace]` | strict xfail: monkeypatch of `_pdf_output.os` | deleted with `write_path` (L125 (1); covered by ctest `write_path`) |
| `test_unit_pdf_compat.py` import of `PdfEditablePage, PdfPage` from `_pdf_document` | passing | the classes come from the public objects: `type(PdfReader(THREE).pages[0])`, `type(PdfWriter(THREE).pages[0])` (checked identical to the private classes) |
| `test_unit_pdf_editor_safety.py::test_rejected_second_image_frame_leaves_no_page` (monkeypatch of `_pdf_images.pictures`) | passing | **kept unchanged**: it patches docling-pdf's own Python decoding step, which stays (L115: Pillow decoding stays), not a pybind11 internal; no public input makes Pillow yield a valid frame and then a broken one |

The seven editor, compat, output, form and render files went from 240 passed, 2 skipped, 8 xfailed to 246 passed,
1 skipped, 0 xfailed. That is +6 rewritten xfails, −2 deleted xfails and −1 deleted Windows-only skip. Run with
`-W error::ResourceWarning`. No `xfail` marker is left in them.

## 4. The parity test's B42 counter (L118 (2))

`_compare_destinations` went from `test_regression_native_parity.py`: its counter and its overwrite of the record's
`has_page`/`page`. The outline-page, open-destination and named-destination records are now compared in full with
`t.check`. The module docstring's B42 sentence went too. Opt-in run
`DOCLING_PDF_TEST_NATIVE_PARITY=1 … -k document_info`: 1 passed in 4.6 s, 466 documents, 89,964 values compared,
0 mismatches. So no integer-page destination differs any more (L114 in the engine, 4f.2).

## 5. End of 4f.6: full suite and pre-commit

`DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources uv run --no-sync pytest tests` (`--no-sync`, as in 4e.4, so `uv
run` could not start a rebuild; the lock change only touches a Windows-only package). Log `/tmp/step4f6b_fullsuite.log`.

| | Count |
|---|---|
| collected | **2373** (at `4aa0972` it would be 2377: 4f.6b deleted 4 tests, see below; so 4f.1–4f.6a added 282 to 4e's 2095) |
| passed | **2353** |
| failed | **2** — `test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building[compatible-…]` and `[after-sync-…]`, the two known environment-dependent failures (same as 4e.4's baseline) |
| skipped | **18** — 4 opt-in parity runs, 9 `clip_bbox` (docling-core#964), 1 annotations groundtruth, 1 Arabic fallback fixture, 1 Linux `setfacl`, 1 MinGW TLS, 1 `/proc` VmRSS; all skips already seen before 4f.6b |
| time | 25 min 47 s |

Compared with 4e's baseline (2074 passed / 2 failed / 19 skipped of 2095), there are no new failures. The skips went
19 → 18 as follows. 4f.4 added the opt-in XMP parity test (+1). 4f.6b deleted that test (−1) and the Windows-only DACL
test (−1), which is skipped on macOS. The other two deleted tests were the strict-xfail `_pdf_output.os` cases. No
new skip.

`uv run --no-sync pre-commit run --all-files`: exit 0. Ruff formatter, Ruff linter, MyPy, uv-lock and the
locale-sensitive number parsing hook all passed. Log `/tmp/step4f6b_precommit.log`.

## 6. Behaviour changes and the open question

**O1 (for the host/user; introduced by 4f.6a's switch to the native binding and finished by this step, not
critical).** The page size of `add_image`/`from_images` (and already since 4f.6a, of `add_table_of_contents`) is
parsed by the binding's `str | Sequence[float]`:

- **(a)** A sequence of the wrong length (`(100,)`, `(1, 2, 3)`) raises `TypeError` (the binding's "incompatible
  function arguments"). Before 4f.6b, `page_size_of`'s unpacking raised `ValueError`.
- **(b)** A sequence of numeric strings (`("100", "200")`) raises `TypeError`. Before 4f it was accepted
  (`float("100")`). Since 4f.6a it failed with `TypeError` after decoding; now it fails before decoding.

**Options:**

1. Accept. This is the recommendation: the types stay `ValueError` for a bad value and `TypeError` for a bad shape
   or type, and no test or document pins (a) or (b).
2. Coerce in Python before the native call: `tuple(float(v) for v in page_size)`, with a length check that raises
   `ValueError`. That is about 4 lines, and it would bring back a small piece of `page_size_of`.

I did not decide this.

Also, not decided by a test: on a `read_only` editor, `add_image` is now refused (`PdfEditError` INVALID_EDIT, as
before) before the image is decoded, where the decoding used to run first.

## 7. Findings

- **Introduced by 4f.6b:** none found.
- **Introduced by 4f.6a, surfaced here:** O1 above (not critical; for decision).
- **Pre-existing, not critical (L42):** none new. The two `test_unit_performance_report` failures are the known
  environment-dependent ones (§5).
- **Upstream:** none.

No backlog entry proposed (B53 not needed).

## 8. Notes for 4f.7

- `test_insert_handle_is_stale_when_page_moves_before_python_receives_it` replaces `editor._native` with a proxy.
  If 4f.7's composition renames or moves the editor's native handle, the test's seam moves with it.
- Still open from 4f.6a §8, outside 4f.6b's scope (L126):
  - `docs/editing.md` and the README for the new keywords (b25).
  - `scripts/benchmarking/*`'s `pdf_parsers.set_loglevel("fatal")` no longer quiets the editor.
  - The compat module's private calls (`_source_of`, `_source_page_count`, `_page_handle`, `self._native.append`).
  - The compat half of L114.
- `docs/api/spec.md` (`:457`, `:496`, `:1117`, `:1131`, `:1167-1168`, `:1263`) still describes the native functions
  as ports of "today's" Python helpers, which are now deleted. The text is right about where the port came from, but
  "today's" is stale. That is a wording fix for whoever next edits the spec, and I did not change it (not in scope).
- `_pdf_images.py` now holds only the Pillow decoding (`Picture`, `read_source`, `pictures`). `_pdf_output.py` holds
  only `write_all`.
