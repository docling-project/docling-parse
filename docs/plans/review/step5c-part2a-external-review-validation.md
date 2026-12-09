# Step 5c part 2, first half (the one Python editor): validation of the external review

**Review:** `review/step5c-part2a-external-review-codex.md` (verdict REQUEST CHANGES, 6 findings).
**Prompt:** `review/step5c-part2a-external-review-prompt.md` (commits `ba7383e`, `acddfac`, `a94e8cc`, `4f08205`).
**Checked at:** `a661d2a` (the commits after `4f08205` change no code this half reviews, except two small shim edits
of the second half that do not touch `append`).

**How it was checked.** Every claim was read against the code, and reproduced with probes under `/tmp/step5c2-val/`:
the gate's tip package (`/tmp/step5c2/pkg-tip`, Python files byte-identical with the tree) copied to
`/tmp/step5c2-val/pkg`, run with `PYTHONDONTWRITEBYTECODE=1`. docling-parse 7.28.0 came from the part 1 parity
venv (`/tmp/step5c1/venv-parity`, `docling-parse 7.28.0`). The privacy scan is `git grep` on tracked files and refs.
Nothing in the repository tree was written except this file.

## Summary

| # | Finding | Classification | L42 | Now or backlog |
|---|---|---|---|---|
| 1 | `_reopen` borrows the caller's `Source` across the GIL release | **LEGITIMATE**: a segfault reproduced | introduced (`a94e8cc`) | **fix now** (one line) |
| 2 | shim `append` takes a foreign or pre-`open()` editor view and copies the wrong page | **LEGITIMATE**: silent wrong output where 7.28.0 refused | introduced (`acddfac`) | **fix now** |
| 3 | `add_table_of_contents(1)` is a `TypeError` | **LEGITIMATE-MINOR**: incomplete D5 | introduced (`ba7383e`) | **fix now** (small; spec already says so) |
| 4 | four guide and spec statements describe removed conveniences | **LEGITIMATE-MINOR** | introduced (the half made them wrong; L209) | **fix now** (docs only) |
| 5 | the GIL test's child program uses an undefined `dp` | **LEGITIMATE-MINOR** | introduced (`a94e8cc`) | **fix now** (test only) |
| 6 | private paths in archived tracked files | **LEGITIMATE-MINOR** as a literal L201 hit; the reviewer's class "pre-existing" is wrong, it is **upstream** | upstream (byte-identical in `v7.28.0`) | **backlog / the owner's decision**; nothing in this half |

No finding is WRONG or NOISE. Findings 1 and 2 are the material ones. Finding 1 is not a crash on ordinary
single-threaded use, but it is a memory-safety defect reachable from pure Python, and the fix is one line.

## Finding 1: `open(Source)` and the source's lifetime (LEGITIMATE, introduced, fix now)

**The code.** `src/python/native.cpp:1440–1450` (`_reopen`) takes `const dp::Source& source`, which borrows the
Python wrapper's own handle, and constructs `dp::PdfEditor(source, …)` inside `release_gil`. Every other entry point
that releases the GIL takes a retained local copy first: the constructor (`:1429–1432`, `local = *source`),
`append` (`:1581`, `const dp::Source local = source`), `overlay_page` (`:1593`), `page_count` (`:1255`) and the
view reads (`:1381`, "a concurrent close() drops only the wrapper's reference"). `_reopen` is the one exception.

**What can go wrong.** `Source.close()` (`handle_idioms`, `native.cpp:643`) releases the wrapper's reference. When
that wrapper holds the only reference (the normal case for `Source.from_bytes(...)` / `from_file(...)`), the C
`dpdf_source` is freed. `dpdf_editor_open` (`src/capi/docling_pdf.cpp:2721`) passes `s.alternatives` by reference to
`open_buffer` (`src/engine/docling_editor.h:925`), which reads it after a wrong first password; after the load fails,
`throw_load_error` calls `has_password()` on the borrowed wrapper again. So a close on another thread during the
load reads freed memory (and races on the wrapper's pointer).

**Reproduced** (`probes/f1_race.py`): `password_aes256.pdf`, a wrong text password with a non-ASCII character (so
the prepared alternatives are tried), a second thread closes the `Source` 0–0.5 ms after the call starts:

| Path | Result |
|---|---|
| `PdfEditor(source)` (constructor), 300 iterations, 2 runs | 300 × `PasswordError`, exit 0 |
| `editor.open(source)`, the wrapper the only reference | **segmentation fault** in 5 of 6 runs (one run crashed within 20 iterations; one run of 300 survived with `ClosedError`) |
| `editor.open(source)`, a second wrapper retained | 300 × `ClosedError` (the reviewer's observation: no crash, wrong error) |
| the fix simulated: `_reopen` given its own `copy.copy(source)` (`probes/f1_fixsim.py`), 3 × 300 | 900 × `PasswordError`, exit 0 |

**Severity.** It needs a program that closes the same `Source` from another thread while `open()` loads it, so it
is not a crash on ordinary use. But a Python program must not be able to crash the interpreter this way, the
binding's own rule elsewhere forbids it, and it is new in this half. Fix now.

**Smallest fix.** `src/python/native.cpp`, `_reopen`: take the copy before the GIL is released and open from it:

```cpp
const dp::Source local = source; // a concurrent close() drops only the wrapper's reference
dp::PdfEditor opened = [&] {
  release_gil r;
  return dp::PdfEditor(local, {strict, read_only, preserve_page_labels});
}();
```

**Test** (in `tests/test_unit_pdf_editor_safety.py`, as a subprocess so a crash fails the test instead of killing
pytest): a loop of about 200 iterations of `Source.from_bytes(<password_aes256.pdf>, "wrongé")`, a
`threading.Timer(random.random() * 0.0005, source.close)`, `editor.open(source)` expecting `PasswordError` or
`ClosedError`; assert the child exits 0. A second, safe assertion: with a second wrapper kept (no free possible),
the error is `PasswordError` (before the fix it is `ClosedError` on every iteration here; after it, `ClosedError`
only if the close lands before the call starts). Without the fix the child segfaults (5 of 6 runs here); the test
is timing-based, like the existing GIL tests.

## Finding 2: shim `append` with a foreign or pre-`open()` view (LEGITIMATE, introduced, fix now)

**The code.** `docling_pdf/compat/pypdf/_compat.py:557–574`: for a native `PdfEditorPage`, `owner = editor` is set
without looking at the view, so the identity check `owner is not source` always passes; then
`index = view.page_no - 1`, a number in whatever document the view belongs to. The recheck at `:573–574` reads
`view.page_no` again, which is just as blind.

**Reproduced** (`probes/f2_foreign.py`; source `pages.pdf`, 200 × 200 pages; the foreign editor `offset_crop.pdf`,
612 × 792):

| Call | This branch | docling-parse 7.28.0 |
|---|---|---|
| `w.append(src, pages=[other.get_page(2)])` | OK; the target gets **`src`'s** page 2 (200 × 200) | `PdfStaleHandleError` "the page handle belongs to another document"; target empty |
| `v = src.get_page(2); src.open(path); w.append(src, pages=[v])` | OK; page 2 of the new document | `PdfStaleHandleError` "the source page list changed …"; target empty |

So a call that 7.28.0 refused now silently copies a different page: wrong output, not a missing feature. The D2 rule
(L187) protects what worked; a refusal turning into wrong output is worse than either.

**The native check exists** (`probes/f2_getpageno.py`): `editor.get_page_no(page=view)` gives
`InvalidArgumentError` "the page belongs to another document" for a foreign view and for a view taken before
`open()`, `StaleHandleError` after a page-list change, and the number for its own view.

**Smallest fix.** In `_compat.py`, resolve every native view through the source editor, in both places:

```python
def _view_index(editor, view):
    try:
        return editor.get_page_no(page=view) - 1
    except InvalidArgumentError:  # a view of another document (or of the one before open())
        raise _stale() from None
```

`index = _view_index(editor, view)` at `:567`, and `_view_index(editor, view)` instead of `_ = view.page_no` at
`:574`. Keep the `owner is not source` check for shim `PdfPage`s.

**Test** (`tests/test_unit_pdf_compat.py`): both rows above raise `StaleHandleError` and leave the target with 0
pages; an own view still appends the right page. Both fail today (they append a page).

## Finding 3: `add_table_of_contents`' leading page number (LEGITIMATE-MINOR, introduced, fix now)

**Checked.** Spec §1.3 (`docs/api/spec.md:342–346`) names `before_page_no` among the leading page-number parameters
that are "positional or keyword (D5, L190)"; L190 approved "positional page numbers on Python editor calls"; audit-4
P5 calls keyword-only page numbers on the primary argument un-Pythonic. In `add_table_of_contents`, `before_page_no`
is the first parameter. The binding still has `nb::kw_only()` before it (`native.cpp:1909`), the stub says so
(`_native.pyi:2245`), and the Python convenience (`pdf_editor.py:307–322`) has no positional slot at all.
Probe (`probes/f3_call.py`, `destinations.pdf`): `editor.add_table_of_contents(1)` → `TypeError`;
`before_page_no=1` → 3 pages. An AST scan of the stub (`probes/f3_ast.py`) finds no other editor or view method
whose leading page number is keyword-only (in `insert_page`, `append`, `add_images` the page number is not first).

7.28.0 was keyword-only everywhere, so nothing a 7.28.0 user wrote breaks, and making it positional later is
additive. But the spec already promises it and this half is where D5 lands, so it is cheapest now.

**Fix.** `native.cpp:1909`: `nb::arg("before_page_no") = 1, nb::kw_only(), nb::arg("title") = …`; regenerate the
stub. `pdf_editor.py`: `def add_table_of_contents(self, before_page_no: int = 1, *, page_size=None,
max_depth=None, **options)` and pass `before_page_no=before_page_no` on. **Test:** one line in
`test_page_numbers_are_positional_and_one_based` (`tests/test_unit_python_editor.py:92`):
`editor.add_table_of_contents(1)` (no outline in `THREE`: returns `[]` after the fix, `TypeError` before), plus the
keyword form.

## Finding 4: stale guide and spec statements (LEGITIMATE-MINOR, introduced, fix now)

All four confirmed with `probes/f4_docs.py`:

| Location | Statement | Today |
|---|---|---|
| `docs/editing/annotations-and-attachments.md:86` | `add_attachment(filename=…, data="Reviewer notes")` | `TypeError` (bytes only) |
| `docs/editing/pages.md:98–99` | "a page handle from any Reader, Writer or Editor" for `add_page` / `insert_page` | Reader and Writer pages: `TypeError`; an editor view works |
| `docs/editing/output-and-encryption.md:136–137` | the editor's `is_encrypted` and `encryption` | `AttributeError` (inspection is `info().encryption`) |
| `docs/api/spec.md:1325` | "Python's typed `bboxes` copy of `rects`" | `get_fields()` is JSON with `rects`, no `bboxes` |

The lines predate the half (`f906bc4`, `29e521a`), but the half removed what they describe, and L209 makes each
part fix the statements its own changes make wrong. The reviewer's fixes are right and minimal; restoring the
conveniences is not needed. For the encryption paragraph, the replacement should say what `info().encryption`
reports (the input, or the planned output once editing starts, if that holds for the native snapshot; check before
writing it). No test; the guides' snippets were run by hand at `4f08205`.

## Finding 5: the GIL test's child program (LEGITIMATE-MINOR, introduced, fix now)

`tests/test_unit_pdf_editor_safety.py:344, 353`: the child imports only `PdfEditor` and catches `dp.Error`.
`a94e8cc` replaced `from docling_pdf.pdf_errors import PdfLoadError` / `except PdfLoadError:` with `except dp.Error:`
without the import. Ran the test (`-k releases_the_gil`, `-p no:cacheprovider`, basetemp under `/tmp/step5c2-val`):
**2 passed**, and the child's stderr shows `NameError: name 'dp' is not defined` in the loader thread after the FIFO
gives EOF (`IoError` from `Source.from_file`). The test checks nothing about the loader's end, so it cannot see this.

**Fix.** Add `import docling_pdf as dp` to the child; set an `Event` in the `except dp.Error:` branch and assert it
after `loader.join(2)`. That assertion fails without the import (the thread dies on `NameError` first).

A related observation, no finding: the FIFO blocks in `Source.from_file` (called by `open()`'s `_source`), which
already releases the GIL and holds no editor lock; the native load in `_reopen` never sees the FIFO. The test
therefore proves `from_file` blocks without the GIL, not that `_reopen` loads outside the editor's lock. By reading,
it does (`opened` is built before `e.call`), so nothing to change now.

## Finding 6: private paths in tracked archive files (upstream; the owner's decision)

**The reviewer's facts hold, its class does not.** Each file below exists in the upstream tag `v7.28.0` and on
`upstream/main`, and every hit line is byte-identical there (`git diff v7.28.0 HEAD` on these files adds only the
"historical replay rows" note of `e27fc8c`, which has no hit). So the class under L42 is **upstream**, not
pre-existing in the fork. None of the hits is the owner's: no owner home folder, no owner host, VM or network name,
no private repository name. They are one upstream contributor's home-folder paths (one user name throughout) and
macOS private temp-folder paths from upstream work.

**Hits (198 lines in 9 files; categories only):**

| File | Lines | Category |
|---|---|---|
| `.plans/completed/fix-runtime-errors.md` | 19, 161, 187, 257, 262 | home-folder path (upstream contributor) |
| same | 189, 211, 212, 220, 223, 224, 229, 232, 235, 256, 261, 267, 268, 272, 284, 286, 288, 291, 323, 324, 325, 369, 370 | macOS private temp-folder path |
| `.plans/completed/render-scaling-iteration-plan.md` | 101, 1087, 1223, 1363, 1364, 1482, 1483, 1558 | home-folder path (upstream contributor) |
| same | 122, 553, 850, 963, 1072, 1205, 1343, 1344, 1441, 1460, 1461 | macOS private temp-folder path |
| `.plans/completed/reduce-memory-footprint.md` | 127–131, 133, 845, 847, 855, 857, 859, 861, 1026, 1061, 1071, 1096, 1124, 1312, 1331, 1332, 1347, 1348, 1432, 1433, 1484, 1493, 1494, 1505, 1506, 1718, 1727, 1728, 1750, 1751, 1839–1843, 1960, 2044, 2048, 2049, 2067, 2068, 2091, 2096, 2097, 2167, 2168, 2170, 2173, 2174, 2344, 2465, 2470, 2471, 2520, 2525, 2526, 2576–2579, 2766, 2870, 2874, 2875, 2922, 2927, 2928, 3264, 3304, 3305, 3319, 3320, 3385, 3488, 3493, 3494, 3509, 3514, 3515, 3706, 3711, 3712, 3726, 3731, 3732, 3750, 3755, 3756, 3924, 3938, 3939, 3965, 3966, 3980, 3984, 4176, 4180, 4181, 4195, 4200, 4201, 4217, 4220, 4227, 4228, 4268, 4269, 4276, 4277, 4293, 4294, 4347, 4361, 4362, 4367, 4368, 4395, 4396, 4425, 4426, 4553, 4558, 4559, 4569, 4574, 4575, 4595, 4596, 4713, 4744 (134 lines) | macOS private temp-folder path |
| `.plans/completed/render-performance-investigation.md` | 281–285 | macOS private temp-folder path |
| `.plans/completed/blend2d-patches-consolidation.md` | 113 (the bare folder), 126 | macOS private temp-folder path |
| `docs/performance_benchmarks/bo20/apple-m3-max-64gib-macos-26-6-2-arm64-arm-64bit/index.md` | 64, 103, 154 | home-folder path (upstream contributor) |
| `docs/performance_benchmarks/bo767/apple-m3-max-64gib-macos-26-6-2-arm64-arm-64bit/index.md` | 64, 103, 154 | home-folder path (upstream contributor) |
| `docs/performance_benchmarks/bo767/amd-ryzen-7-9800x3d-8-core-processor/index.md` | 64, 98, 144 | home-folder path (upstream contributor, Linux) |
| `docs/performance_benchmarks/bo767/apple-m3-max-64gib-macos-26-6-2-arm64-arm-64bit/provenance.json` | 360 | home-folder path (upstream contributor) |

Totals: 23 home-folder lines (6 files), 175 temp-folder lines (5 files); no system temp folders
(the `/var/…` per-user kind), session-style folders, host or VM names, private network addresses, private repository
names or credentials. Not counted, as public or not private: the owner's GitHub handle and the upstream maintainer
entries (`MAINTAINERS.md:3`, `pyproject.toml:25`, the fork's name in `LEDGER.md`), two public commit identities in
`.plans/completed/blend2d-fork-migration.md:62–63` (upstream), corpus file names that look like UUIDs, the rule text
itself (`HOST-PROMPT.md`, L201, L215, the review prompts), the VM software and its command-line tool by product name, the
placeholder key name in `standalone-multilanguage-bindings.md:580`, and an SDK version number.

**Pushed:** all 198 lines are on `origin/docling-pdf` (equal to `HEAD` for these files, last pushed `850083d`) and on
the fork's `origin/main` (an ancestor of `origin/docling-pdf`), and they were public before the fork on
`upstream/main` and in `v7.28.0`. The editor half's own diff and commit messages (`70b5b17..4f08205`, and
`70b5b17..HEAD`) hold no hit except the rule text in the two review prompts.

**Options (the owner's; none is needed for this half):**
1. **Leave them,** recording that upstream-inherited archive files are outside L201 (as L215 did for `/tmp/<step>/`).
   They reveal nothing about the owner, and the same text stays public upstream whatever the fork does.
2. **A forward commit that sanitizes the current tree** (home folders to `~`, temp paths to `/tmp/…`, values and
   output kept). History keeps the old text (upstream's too), and the draft PR to upstream then shows edits to 9
   upstream files unrelated to the port (L70).
3. **Remove `.plans/completed/` from the fork** (a deletion with its reason, L60), with the same history caveat and
   a larger upstream diff. The benchmark files would still need option 1 or 2.
4. **Ask upstream** to sanitize its own files, so a later merge carries the change.

Rewriting history is not an option without the owner (pushed history moves forward only).

## Fix now (one commit each or one together, all introduced in this half)

| # | Files | Change | Test that fails without it |
|---|---|---|---|
| 1 | `src/python/native.cpp` (`_reopen`) | `const dp::Source local = source;` before `release_gil`, open from `local` | subprocess loop closing the `Source` during `open()` (segfault today) |
| 2 | `docling_pdf/compat/pypdf/_compat.py` | resolve native views with `editor.get_page_no(page=view)`, `InvalidArgumentError` → `StaleHandleError`, at selection and recheck | foreign view and pre-`open()` view raise `StaleHandleError`, target empty |
| 3 | `native.cpp:1909`, `_native.pyi` (regenerated), `pdf_editor.py:307` | `before_page_no` before `*` | `editor.add_table_of_contents(1)` |
| 4 | the three guides, `spec.md:1325` | bytes, editor views, `info().encryption`, no `bboxes` | none (docs) |
| 5 | `tests/test_unit_pdf_editor_safety.py` | import `dp`; assert the loader reached its handler | the new assertion |

Backlog: finding 6 only, as the owner decides. Nothing else from this review goes to the backlog.

## Questions for the owner

- **Q (finding 6):** which option for the upstream-inherited paths: leave and record an exception, sanitize by a
  forward commit, remove the archive, or ask upstream?
