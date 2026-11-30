# Step 4a.3 implementation report: the Python surface of the request/run contract

Base `c9829f4` (tree clean). Inputs: L64, L63, L62, L60 (they override the scoping report where they differ),
L56, L54, L42, L40; `review/step4a-scoping.md` §1.2 (Python rows), §2.2, §3.1, §3.5, §5 and §6 (4a.3 rows), §7
(A3, A4, b4, b6, b9, b11); `review/step4a2-implementation-report.md` (D1, D2); plan §6, §9.3. Route: macOS arm64
(Apple M3 Max), Apple clang, CPython 3.15.0 (`.venv`), nanobind 3.1.0. No Linux, Windows or container run
(brief). **MSVC: not verified** (A7).

**Verdict: done.** `docling_pdf._native` binds the 4a.2 contract (requests, `run(requests)`, `unload`, `cancel*`
without the call mutex, `close()` = cancel + release, `page_count(source)`, per-category exceptions with
`password_supplied`, `set_log_callback` with deferred delivery) and replaces the temporary 3c adapter. All 80 TSV
rows run in Python (`PENDING_4A3` removed). The deadlock test passes 20/20 and its bite (a GIL-taking trampoline)
hangs 10/10; cancel and close from a second thread wake a blocked `next()` (10/10 each) and their bite fails.
No C ABI or C++ SDK change.

## 1. Commits

| Commit | Subject |
|---|---|
| `11d2289` | feat(python)!: _native request/run contract, typed errors, deferred log callback (4a.3) |
| `b8ad5f5` | feat(python): re-export the native API lazily from docling_pdf (4a.3) |
| `fdfa1fe` | docs(4a.3): spec Python column; README native API examples and v8 note |
| `950e3f2` | test(4a.3): say what the cancel/close bite shows |
| (this report) | docs(4a.3): implementation report |

All as the configured user with `-s` and the `Co-Authored-By` trailer. `11d2289` is marked `!` with a
`BREAKING CHANGE:` paragraph: `_native.Parser` loses `renderable=`, `run()` takes a sequence of `PageRequest`,
errors are raised as per-category subclasses of `Error` (still `Error`, so `except Error` keeps working).
`_native` was never re-exported or released before this step (L56 b4), so no released API breaks.

`git diff --stat c9829f4..950e3f2`:

```text
 README.md                             |  70 ++++-
 docling_pdf/__init__.py               |  77 +++++-
 docling_pdf/_native.pyi               |  95 ++++++-
 docs/api/spec.md                      |  90 ++++---
 src/python/native.cpp                 | 340 +++++++++++++++++++++---
 tests/test_unit_native_conformance.py | 483 ++++++++++++++++++++++++++++++++--
 6 files changed, 1050 insertions(+), 105 deletions(-)
```

Source (`native.cpp`, `__init__.py`): ≈ +330 lines net; the rest is the runner and its tests, the stub and docs.
Deleted: only what the new API replaces (the `parser_3c` adapter, `Parser(renderable=)`, the zero-argument
`run()`, `PENDING_4A3`).

## 2. Python surface added

| Name | What |
|---|---|
| `PageRequest.all(doc, renderable=False)`, `.pages(doc, pages, renderable=False)`, `.range(doc, first, last, renderable=False)`, `.document` | the SDK value type; `DecodeOptions` as keyword arguments |
| `Parser(threads=4, max_pending_results=32)` | `renderable` moved to the request |
| `Parser.run(requests: Sequence[PageRequest]) -> Run`, `Parser.unload(doc)` | GIL released, under the parser's call mutex |
| `Run.cancel()`, `Run.cancel_document(doc)` | GIL released, **no call mutex** (§3.5) |
| `Run.close()` / `with` / destruction | cancel, then the call mutex, then release (b4) |
| `page_count(source) -> int` | module function; load errors as `Parser.load` |
| `set_log_callback(callback: Callable[[LogLevel, str], None] \| None)` | deferred delivery (A3) |
| `PasswordError` (`password_supplied`), `DamagedError`, `UnsupportedError`, `IoError`, `UnknownError`, `InvalidArgumentError`, `MissingContentError`, `ClosedError`, `CancelledError`, `FatalError`, `InternalError` | subclasses of `Error(RuntimeError)` (b9); the edit categories raise `Error` until 4e; `PageResult.error` and `PageResult.page` give `UnknownError` |
| `Source.from_file(utf8_path: str \| os.PathLike, password=None)` | L62 (d), nanobind's `std::filesystem::path` caster, then UTF-8 |

**Re-export.** `docling_pdf/__init__.py` maps all 35 public `_native` names to `docling_pdf._native` in
`_LAZY_EXPORTS` (plus the `TYPE_CHECKING` imports), so `import docling_pdf as dp; dp.Parser` loads `_native` on
first use. **Collisions: none.** Before this step `docling_pdf` exported only `PdfEditor` and
`PdfExtractionMode` (and its submodules `pdf_parser`, `pdf_errors`, `pdf_editor`, `compat`, `_pdf_*`); none of the
new names was a public `docling_pdf.<name>` before, and none equals a submodule name. The legacy
`pdf_errors.PdfUnsupportedError`/`PdfPasswordError` and `pdf_parser`'s names keep their modules and meaning.
Checked: every `dp.<name>` is the `_native` object, and the set of public `_native` names equals the export list.

## 3. How each item is implemented, and its proof

| Item | Implementation | Proof |
|---|---|---|
| **A3** deferred log delivery (§3.1, b6) | `set_log_callback` installs the SDK callback `queue_record` once; it copies the message, then under a **leaf** `std::mutex` appends `{level, message}` to a `std::deque` (capacity 1024) or counts a drop; it never touches the GIL or another lock. `release_gil`'s destructor, after the GIL is back, calls `drain_logs()`: it swaps the deque out under the leaf lock, appends one `"N log records dropped"` record (at the highest dropped level) when there were drops, and calls the Python callable per record. So every call that released the GIL drains on return: `Parser(...)`, `load`, `unload`, `page_count`, `run`, `next`, `cancel*`, `render`, `Source.from_*`, `page_count(source)`, `close`, destruction. `set_log_callback` drains to the previous callable before changing it; `None` removes the library callback, drains the rest, then drops the callable. A callable's exception goes to `PyErr_WriteUnraisable` (`discard_as_unraisable`); a thread-local flag stops a nested drain when the callable calls docling-pdf. Messages are decoded as UTF-8 with `replace`. The queue is never freed (the library may log during static destruction); the callable is a raw strong reference, read and written with the GIL. Lock order: `queue_mutex` → loguru `s_mutex` → leaf; the GIL is taken under none of them. The setter keeps the GIL while it takes `s_mutex` (GIL → `s_mutex`), which is safe because nothing takes the GIL under `s_mutex` | `log_callback` row; `test_log_callback_cannot_deadlock` (+ bite, §5.1); `test_log_queue_drops_newest_and_counts`; `test_log_callback_errors_and_reentry`; `test_default_log_level_is_error` |
| default level ERROR (A2) | the library's (4a.2); `_native` uses `libdocling_pdf` | `test_default_log_level_is_error`: a fresh process with a callback and no `set_log_level` gets no record from a load (which logs INFO) and ≥ 1 ERROR record from `not_a_pdf.bin` |
| **§3.5** cancel without the call mutex; close = cancel + release | `py_run` holds the SDK `Run` in a `std::shared_ptr`. `cancel*` copy it under a short pointer mutex (`ptr_m`) and call the thread-safe C function with the GIL released; `next()` takes the call mutex `call_m`, then copies; `close()` copies, **cancels**, then takes `call_m` and resets the pointer; the last copy is released after the locks, with the GIL released (it may join the workers). `total` reads under `ptr_m` (a copy dropped with the GIL held could be the last). Lock order `call_m` → `ptr_m`. Parser keeps 3c's `guarded<T>` | `test_cancel_and_close_wake_next[cancel/close]` (+ bite, §5.2) |
| **A4** cancelled run ends quietly | SDK `next()` → `nullopt` → `None`; `__next__` raises `StopIteration` | `cancel_run` row: `list(run) == []`, `next()` is `None` twice, repeated `cancel()` is a no-op; `detached next` |
| **L62 (1)** no order promised | the runner compares sorted (`_drain`), as C/C++ | every run row; `run_order` |
| **L62 (a)** detached handles, overlap rejection | the C ABI's; Python adds nothing (a detached run's `close()` cancels, a no-op) | rows `detached next/cancel/release`, `overlap ×2`, `second_run ×2`, `load_during_run` |
| per-category exceptions (b9) | `PyErr_NewExceptionWithDoc` subclasses of `Error`, indexed by category code; the translator catches `PasswordError` first (for `password_supplied`), then `Error` and raises the category's class; `make_error` also builds `PageResult.error` | the runner's `_status` asserts `type(e) is` the category's class on **every** error row and `password_supplied` on the password rows (`load_error`, `page_count_source` with and without a password); `test_error` (`InvalidArgumentError`, `IoError` is not `OSError`) |
| **L62 (d)** `os.PathLike` | `std::filesystem::path` argument, `u8string()` | the runner's `_doc` and the contract rows pass `pathlib.Path` (`Source.from_file(CONFORMANCE / row.file)`) |
| **L62 (d)** README | a "native API (preview)" section: a whole document, selected pages through requests, a page error, an early `break` that keeps a column (leaving `with` cancels and releases the run, then `unload`), and the sentence that the parser has no random-access page reader by design. The v8 note drops "The API is unchanged" and lists `DoclingPdfParser`/`PdfDocument`, `visualize.py`, the Python 3.11 floor, qpdf 10/RHEL 9 | the examples were run against `pages.pdf` and `damaged_page.pdf` (`/tmp/step4a3/scripts/readme_check.py`; the selected-pages example with a range inside the five-page file): words of pages 1–5, the renderable page rendered `(400, 400, 4)`, page 2 of the damaged file as `UnknownError` naming "page 2 of 2", and `x0 == [20.0]` read after the `with` block and `unload` |
| conformance runner | `PENDING_4A3` removed; `_contract_row` implements the 12 contract verbs as the C++ runner does (one worker, one pending result); `page_count_source` and `log_callback` beside the other library verbs | 80 rows pass |
| spec | §1.3 Python paragraph, §1.9 (re-export, `DecodeOptions`, Run with cancel/close, Log callback, Paths, GIL list), the Python cells of §2, §4, §5, §6.1, §6.2, §10 and §11 | review of `docs/api/spec.md` |
| stub | regenerated with `nanobind.stubgen` | no drift after the final build |

## 4. Deviations from the scoping report and the ledger

| # | Scoping / ledger / spec | Built | Why |
|---|---|---|---|
| D1 | spec §1.3 (3c text): "Per-category subclasses **and their mapping onto `PdfLoadError`/`PdfPasswordError`** are 4a.3" | subclasses of `Error` only; no mapping onto the legacy classes | scoping §1.2 and b9 (accepted in L60) say "all subclasses of `Error(RuntimeError)`". The legacy `category` is a `PdfLoadErrorCategory` (str enum), the new one an `ErrorCategory`, so one class cannot be both; the legacy classes go with the legacy parser in 5b. The spec sentence is replaced. **Host: confirm.** |
| D2 | scoping b16: no README new-API section until 4b | a README section with the four L62 (d) examples | L62 (d) overrides b16 |
| D3 | §3.1: "one 'N records dropped' record" (level unspecified) | at the highest level among the dropped records; the text is `"N log records dropped"` | it stays at or above the threshold the user set |
| D4 | §3.1 drains "in `set_log_callback` itself" | before a change, to the previous callable; on `None`, after the library callback is removed | records queued under one callable go to it. Consequence: records that a callable itself causes while this last drain runs go to stderr (the callback is already removed) |
| D5 | — | capacity fixed at 1024, not configurable | no caller asked; the drop test mirrors the constant (`LOG_QUEUE_CAPACITY`) |
| D6 | C++ has `run(std::initializer_list)` | Python `run()` takes one sequence only | a list literal is Python's initializer list |
| D7 | scoping §3.5: "copies it under a short lock" | also `total` reads under that lock instead of copying | a copy dropped with the GIL held could be the last reference and join workers under the GIL |

## 5. Verification

Builds: `uv sync --reinstall-package docling-pdf` (in-tree `build/`, ≈ 6 min each: the bundled external projects
rebuild every time); `/tmp/step3b1/build-py` for ctest.

| Check | Result | Baseline (after 4a.2) |
|---|---|---|
| checkpoint `11d2289`: `tests/test_unit_native_conformance.py` | 97 passed | 62 passed, 29 skipped (91) |
| `tests/test_unit_native_conformance.py` after the final rebuild | **97 passed** (80 rows, 0 skipped; 17 tests) | 62 / 29 skipped |
| `_native` stub drift (`checks.yml` step) after the final rebuild | **no drift** | no drift |
| affected: `tests/test_unit_threaded_*.py`, `tests/test_unit_resource_lookup.py` | **24 passed** | — |
| `uv run pytest tests/test_unit_*.py` | **1265 passed, 2 failed, 14 skipped** (1281) | 1230 / 2 / 43 (1275): +29 rows now pass, +6 new tests |
| the 2 failures | `test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building[compatible-…]`, `[after-sync-…]`: the known environment-dependent failures | same |
| ctest, normal build (`/tmp/step3b1/build-py`, rebuilt; it recompiled only `_native`) | **20/20** | 20/20 |
| `uv run pre-commit run --all-files` | **all passed** (final tree, with this report) | green |
| README examples (`readme_check.py`) | as in §3 | — |

### 5.1 Deadlock test and its bite

`test_log_callback_cannot_deadlock` runs `_DEADLOCK_CHILD` in a subprocess (timeout 60 s in pytest): level INFO,
a callback set; two Python threads each loop a 4-worker parser over four loads of `damaged_page.pdf` (load
chatter, an ERROR record per damaged page, unloads); the main thread, for 2 s, toggles
`set_log_callback(None)`/`set_log_callback(callback)` and calls GIL-held methods (`page.cells`,
`page.intersects`, `run.total`).

| Run | Result |
|---|---|
| tree code, `loop_deadlock.py 20 2 60` | **20/20 ok**, each 2.1 s, ≈ 3.1–3.3 million toggles and ≈ 7,900–9,200 delivered records per run |
| **bite (a)**: `set_log_callback` installs a direct trampoline that takes `nb::gil_scoped_acquire` and calls the callable (scratch edit of `native.cpp`, rebuilt), `loop_deadlock.py 10 2 30` | **10/10 timeouts** |
| bite (a), pytest | `test_log_callback_cannot_deadlock` **fails** (`TimeoutExpired` after 60 s) |

### 5.2 Cancel and close from a second thread while `next()` waits

`test_cancel_and_close_wake_next[cancel|close]`: one worker, one pending result, one page that takes the worker
≈ 0.8 s; the main thread blocks in `next()`; a second thread calls `run.cancel()` or `run.close()` after 0.3 s.
`next()` must return `None` (A4) within 0.8 s; after `close()` the run is closed (`ClosedError`), after `cancel()`
`next()` stays `None` and iteration is empty. Subprocess, timeout 60 s.

| Run | Result |
|---|---|
| tree code, `loop_cancel.py 10 60` | **cancel 10/10, close 10/10**; `next()` returned 0.302–0.305 s after start (≈ 3 ms after the call) |
| **bite (b)**: `cancel*` take the call mutex and `close()` does not cancel first (same scratch build as (a)) | cancel 3/3 and close 3/3 fail: `next()` returns the slow page, not `None`; both pytest cases **fail** |

The bites were made in the tree, built, run and reverted (`git checkout src/python/native.cpp`), then the module
was rebuilt and every check above was rerun on the reverted build. The first bite build did not compile (a
most-vexing-parse in the bite code), and **`uv sync` still reported success and left the previous module
installed**; it was caught because the bite did not bite and the `.so` timestamp had not changed (§6).

### 5.3 ctest (normal build)

`cmake --build /tmp/step3b1/build-py -j8` (no warning; only `native.cpp` and the `_native` link were rebuilt, so
the C ABI and SDK binaries are 4a.2's) and `ctest --output-on-failure`: **20/20** in 7.9 s, as the baseline. The
`build-native` tree was not rerun: no C, C++ or engine source changed.

### 5.4 Drop accounting

`test_log_queue_drops_newest_and_counts`, in process: a 400-page document at level INFO. A warm-up run, then a
reference run with one worker and one pending result (drained at every `next()`, no overflow) gives the total
`T` (53,200 records); then four workers with 400 pending results while the main thread sleeps 1 s without any
docling-pdf call. The first drain must deliver exactly 1024 records, then one `"N log records dropped"`, and
`delivered − 1 + N == T`. The warm-up is needed because the first use of a base font in a process logs its
metrics once (≈ 300 INFO records; measured, `/tmp/step4a3/scripts/count.py`).

## 6. Backlog candidates (L42; not entered in the ledger)

| Item | Class | Evidence |
|---|---|---|
| `uv sync --reinstall-package docling-pdf` reported success after `native.cpp` failed to compile, and installed the previous `_native` (`build/_native*.so` and the in-tree copy kept their earlier timestamp; `build/CMakeFiles/_native.dir/src/python/` held only `native.cpp.o.d`). Observed once, not reproduced (a rebuild costs ≈ 6 min); `local_build.py`'s `run()` checks `"returncode=0" in str(...)`, which looks right, so the cause is open. A verification hazard: a broken binding can test as the old one | pre-existing (build tooling) | §5.1; `/tmp/step4a3/sync-bite.log` |
| Setting the Python log callback while workers log exercises B27 (loguru reads `s_max_out_verbosity` without its mutex) millions of times in the deadlock test; benign as B27 says | upstream (loguru), = B27 | §5.1 |
| Log records reach Python only when some thread returns from a docling-pdf call; a consumer idle in Python sees them late (by design, A3; documented in spec §1.9 and the README) | by design | spec §1.9 |
| `uv sync --reinstall-package` rebuilds every bundled external project (qpdf, libjpeg, lcms2, openjpeg, …) each time, ≈ 6 min on the M3 Max, even when only `native.cpp` changed | pre-existing (build tooling) | `/tmp/step4a3/sync-bite2.log` |

No bug in the C ABI or the C++ SDK was found; nothing critical.

## 7. Proposed deletions for user decision

None. `DoclingThreadedPdfParser`, `PageParseResult`, the pybind11 module and their tests stay until 5b (L60 b11);
`release_native_memory_every_n_pages`, `native_memory.h`, `do_thread_safe` and the parser/renderer split are not
touched.

## 8. Not verified

- Linux/libstdc++, x86-64, MSVC (A7), CI, CPython other than 3.15 (stub drift is checked with 3.15 only).
- The split (limited-API) build of `_native` (not built in this step; `release_gil`'s destructor and the drain use
  only limited-API calls, `PyUnicode_DecodeUTF8`, `PyErr_Occurred`, `PyCallable_Check`).
- Python under a sanitizer (b17: no Python under TSan); the lock-order argument for the deferred queue rests on
  the code reading in §3 and on the deadlock test with its bite.
- A fatal run in Python (`FatalError` from `next()`; no fault-injection seam, as in 4a.1/4a.2).
- The full `uv run pytest tests` and the RHEL/Ubuntu container replays (4a.4).

Scratch: `/tmp/step4a3/` (logs, `scripts/` with the loop, README and count scripts, `native.cpp.good`; ≈ 1 MB).
No scratch tree, container or build directory was created; `/tmp/step3b1/build-py` was rebuilt in place.
