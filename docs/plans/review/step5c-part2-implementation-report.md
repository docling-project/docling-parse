# Step 5c part 2 — implementation report

**Scope:** `review/step5c-part2-scoping.md` §7 (five serial agents, 11 commits), with the owner's answers L217
(Q69–Q73). Each agent adds its section and a hand-over; the gate agent adds the part's summary.

---

## Agent 1 — the one Python editor (commits 1–3)

**Status: commits 1 and 2 done; commit 3 is half done (saved as a patch, not committed).** The budget ran out in
the test migration of commit 3. The tree is clean at commit 2, which is green.

### Commits

| Commit | What |
|---|---|
| `ba7383e` refactor(python) | `docling_pdf.PdfEditor` becomes a subclass of the native editor plus the source forms (path, bytes-like, stream, `Source`, another editor; `password=` for the non-`Source` forms; the same for `append`), `write(target)` and `add_image` / `from_images` (Pillow). The v7 layer (`pdf_editor.py`, `_pdf_document.py`, `pdf_errors.py`, `_pdf_output.py`) moves to `compat/pypdf/` (`_editor`, `_document`, `_errors`, `_output`) as the shim's private base. D5 (L190): the leading page-number arguments of the native editor calls are positional (`native.cpp`, stub regenerated). Live-bug tests (`tests/test_unit_python_editor.py`, 7 tests). The v7-shape tests are re-pointed at the private base. `PdfExtractionMode` leaves the package; both benchmark scripts use the one editor |
| `acddfac` refactor(compat) | `compat.pypdf` calls the one editor and its native page views directly: one 0/1 translation, at compat's boundary. The read adapters the shim needs move into `compat/pypdf/_compat.py` and `_page.py`; the reflective page-edit calls and the dead bookmark branch are not carried over. One error family (Q69). New `test_compat_reader_password_forms` (part 1 candidate 5) and `test_page_numbers_cross_one_translation`. The private base is now dead code that only the v7-shape tests import |

### What ran

| Check | Commit 1 | Commit 2 |
|---|---|---|
| Build (`/tmp/step5c2/build`, Python module, C API, threaded tests) | ok | no C/C++ change |
| ctest | 14/14 | (same binaries) |
| C and C++ conformance | 1,100 rows, 0 failures each | (same) |
| `cargo test` 1.100.1 | 27 passed | (same) |
| Python tests | the 13 touched files incl. `test_unit_native_conformance.py`: all pass | the 12 touched files: **315 passed** |
| `pre-commit` on the changed files (`UV_NO_SYNC=1`) | all hooks pass | all hooks pass |
| Public `dpdf_*` | 199 + 1 private (no C change) | same |

### Output differences

- **Parser output: none** (no engine or C API change; L139, L143).
- **The shim (`compat.pypdf`):** the scoping's D2 probe (`/tmp/step5c2/d2probe.py`, `d2b.py`) gives the same output
  as before on every call, except the error class and message of a refused password (`PdfPasswordError: Failed to
  load document with key <path>` → `PasswordError: PDF buffer: invalid password`). That is Q69's accepted change; the
  message is now the native one (the v7 prefix with the path is gone). No other result changed.

### Choices and small deviations (for the review)

1. **Commit 3's deletion of the v7 layer.** The scoping deletes `_pdf_document.py` and the v7 `pdf_editor.py` in
   commit 2. The v7-shape tests still import them, so commit 2 keeps them as dead code under `compat/pypdf/` and
   commit 3 deletes them with the tests' move; each commit stays green.
2. **Native error classes carry class defaults** (`_category` per subclass, `_page_number = None` on `Error`;
   `native.cpp`), so an error raised from Python (`dp.UnsupportedError("…")`) has `category` and `page_number`.
   Python only; needed because the shim and `write` now raise the native classes.
3. **Package exports** `PdfEditorPage`, `Picture` and `EncryptionAlgorithm` (the one editor's own types; compat may
   use public names only).
4. **`open()` leaves the editor.** The native editor cannot reopen in place (a nanobind object is constructed once);
   a new `PdfEditor(source)` replaces it.
5. **Which v7 conveniences leave with the v7 editor (owner/host to confirm).** Per scoping §3.1.2 the one editor is
   the native editor plus source forms, `write` and Pillow, so these go: the dict reads (`metadata`, `outline`,
   `named_destinations`, `open_destination`, `page_labels`, `encryption`, `permissions`, `attachments`, …; now
   `info()` tables, or `compat.pypdf`), `extract_text` / `PdfExtractionMode` (`page(n).text(mode)`), `render_page`
   (`page(n, True).render(scale)`), `add_blank_page` (`insert_blank_page(count + 1, …)`), `merge`,
   `get_form_text_fields`, `loglevel=`, dict returns of `get_fields` / `get_object` / `trailer` / `annotations` /
   `add_annotation` (JSON text), `PdfBox` boxes (`Rect`), compat pages as `overlay_page` / `insert_page` sources and
   `PdfEditor(source=reader)` (a native view or the reader's bytes instead), **`encrypt`'s `allow_*` keywords and
   algorithm strings** (the native `permissions` bits and `EncryptionAlgorithm`), and **`"#rrggbb"` colours**.
   The last two are worth a look: spec §1.9 says "the `allow_*` names stay in the Python layer, b7", and Python has no
   `DPDF_PERMIT_*` constants, so a Python user now writes raw `/P` bits. Keeping `allow_*` on the one editor is a
   small Python convenience (~30 lines); it is not added here (scope), the host may decide.
6. **A page of a closed compat reader** refuses every read with `ClosedError` (it was `PdfEditError`, UNKNOWN); the
   native view alone would still read, since it holds its own handle.

### Deletions (L60, L168)

None committed yet. Planned in commit 3 (the patch): the four v7 files under `compat/pypdf/` (reason: the second
editor, removed by L184 (2); the shim no longer uses them since `acddfac`); `test_all_editor_parameters_are_keyword_only`
and `test_editor_rejects_positional_and_zero_page_arguments` (reason: they assert the opposite of D5, L190; positional
page numbers and the refused page 0 are now `test_page_numbers_are_positional_and_one_based`). Every other deletion in
commit 3 needs its reason (covered by an `editor.tsv` / `editor4f.tsv` row and only the v7 shape left).

### The D2 list (scoping §3.1.3) as implemented

- **Works today:** every call in the scoping's "works today" table still works with the same result (D2 probe, above).
  Tests that exist: the ones the table names (all pass at `acddfac`), plus the new
  `test_compat_reader_password_forms`. **Still to write (commit 3):** `test_compat_document_reads`,
  `test_compat_page_reads`, `test_compat_writer_document_edits`, `test_compat_writer_annotations`.
- **The 22 gaps, deferred (Q70; one backlog row for the host):** (1) `metadata["/Title"]`, (2) `metadata.title`,
  (3) `.author`, (4) `.creation_date` (pypdf's `DocumentInformation`); (5) `metadata` without `/Info` is `{}`, not
  `None`; (6) `/Trapped` and other non-text `/Info` values dropped; (7) `reader.decrypt(pw)`; (8) `outline[i].title`
  (outline objects); (9) `get_destination_page_number(item)`; (10) `get_fields()` lists terminal fields only (199
  against pypdf's 229 on `f1040.pdf`, C-1); (11) old `/Dests` names lose their `/` (C-2); (12) `page.images[i].image`
  (the shim has `to_pil()`); (13) `page["/Annots"]`, (14) `page.get(…)`, (15) `reader.trailer`, (16) `generic`
  objects (raw object model); (17) `page.compress_content_streams()`, (18) `writer.compress_identical_objects()`;
  (19) `writer.update_page_form_field_values(page, fields, auto_regenerate=)`; (20) `writer.remove_images()`,
  (21) `remove_text()`; (22) the `writer.metadata = …` / `writer.page_mode = …` setters. Each failed the same way in
  docling-parse 7.28.0's shim.

### Backlog candidates (L42)

1. **Python has no `DPDF_PERMIT_*` constants** for `encrypt(permissions=)` (introduced by the one editor dropping
   `allow_*`; see choice 5). Small; the host decides whether it lands in part 2.
2. **A file source's load error says "PDF buffer: …"** (the native message names a buffer for a path). Pre-existing,
   cosmetic.
3. The scoping's C-1 and C-2 (`get_fields` terminal only; `/Dests` key spelling): pre-existing, upstream shim; part
   of the deferred gaps row.

---

## Hand-over (for the agent finishing commit 3, then agent 2, page frame)

**State.** Branch `docling-pdf` at the commit of this report (after `acddfac`), tree clean, nothing pushed. The
in-tree `docling_pdf/_native.cpython-315-darwin.so` and `libdocling_pdf.dylib` are **restored to the originals**
(sha1 `da3f5aba…`, `8cfd01fb…`; copies in `/tmp/step5c2/orig/`), so they are stale against the source (commit 1
changed `native.cpp`): `check.sh swap` before any Python test, copy the originals back at the end. Fresh copies of
the commit-2 build: `/tmp/step5c2/fresh/`.

**Commit 3 is half done.** `/tmp/step5c2/commit3-wip.patch` (`git apply`; it applies at the report's commit) holds:
the deletion of the four v7 files under `compat/pypdf/`; the v7-shape test files pointed at `docling_pdf.PdfEditor`
and the native errors (`PdfEditError` → `dp.Error`, `PdfStaleHandleError` → `dp.StaleHandleError`, …); a tests-only
helper (`/tmp/step5c2/editor_reads.py`, to go to `tests/editor_reads.py`, imported as `er`) with plain-value reads of
the one editor (`er.text`, `er.outline` (1-based tree), `er.fields`, `er.obj`, `er.rendered_page`,
`er.add_blank_page`, `er.named_destinations`, `er.open_destination`, `er.page_labels`, `er.text_fields`,
`er.reader(editor)` for the shim-owned dict reads, `er.size(rect)`); `bytes(x.to_bytes())` everywhere; overlay
sources as native views. With it applied, about **100 tests still fail** (list and messages:
`/tmp/step5c2/commit3-wip-pytest.log`). Groups: v7 conveniences the one editor dropped (`encrypt` with `allow_*` or
algorithm strings, `"#rrggbb"` colours, `PdfEditor(source=reader)`, compat pages as sources, `set_page_box` with a
`Rect`, `open()`, `loglevel=`); `render_page`'s argument checks (the render tests: rewrite on `page(n, True).render`
or delete as covered); the three subprocess tests in `test_unit_pdf_editor_safety.py` (inline v7 code);
`test_unit_pdf_compat.py`'s four v7-editor tests (delete two per D5, rewrite or move the other two); a few
`er.reader(...)` replacements that hit a compat writer variable named like an editor. Per test: move to
`compat.pypdf`, rewrite on the one editor, or delete with the covering conformance row as the reason (L60, L168).
Then commit 3's docs (L209): `README.md` (migration notes `:118-135`: the dict reads live in `compat.pypdf`; the
`pdf_errors` → native name map (`PdfLoadError` → `DamagedError` / `IoError` / `PasswordError` by category,
`PdfPasswordError` → `PasswordError`, `PdfEditError` → `InvalidEditError` / `InvalidArgumentError` / …,
`PdfStaleHandleError` → `StaleHandleError`, `PdfWriteError` → `WriteError`, `PdfUnsupportedError` →
`UnsupportedError`); the editor example `:196-215`), `docs/editing.md` and `docs/editing/pages.md` (v7 shapes),
`docs/api/spec.md` §1.3 (`:109-111`, the two hierarchies sentence), §1.9 (the editor bullet: positional page numbers,
source forms, `write`, Pillow; the stale "not yet `PdfEditor`" sentence) and §11's Python column;
`scripts/benchmarking/README.md` (one mention). Then the four D2 tests above and this report's commit-3 rows.

**Build dir, reusable.** `/tmp/step5c2/build` (configured as the part 1 hand-over: Release, `.venv` Python,
nanobind from `.venv`, `DOCLING_PDF_BUILD_THREADED_TESTS=ON`, `DOCLING_PDF_BUILD_C_API=ON`; first build about 5
minutes, incremental under a minute). `/tmp/step5c2/check.sh build|swap|ctest|rows|cargo|py <files>` as part 1's
(logs in `/tmp/step5c2/*.log`; cargo target `/tmp/step5c2/cargo-target`). Stubs after a swap:
`DOCLING_PDF_RESOURCES=$PWD/docling_pdf/pdf_resources uv run --no-sync python -m nanobind.stubgen -q -m docling_pdf._native -o docling_pdf/_native.pyi`.
Hooks: `UV_NO_SYNC=1 uv run --no-sync pre-commit run --files …` (run until no file changes; mypy runs on
`docling_pdf tests scripts`). Bindgen: not needed so far (no header change); recreate the container as in the part 1
hand-over when agent 2 changes the header.

**Baselines at `acddfac`.** ctest 14/14; C and C++ conformance 1,100 rows, 0 failures; Python conformance 1,124 rows
(passes); `cargo test` 27; **199 public `dpdf_*` + 1 private**; the 12 editor/compat test files 315 tests, all pass.
The full suite was not run (L40; the gate runs it).
