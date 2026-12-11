# Step 2b external review: validation

- Review checked: `review/step2b-external-review-codex.md`, Codex, APPROVE WITH CHANGES, 6 findings and a CI recommendation. It is the only review; the opencode run was aborted (L28).
- Code: `git diff a3fb8c4 1477a75 -- . ':!docs/plans'`. HEAD `6fd1d45`. The code is identical to `193ee6d` (`git diff 193ee6d HEAD -- . ':!docs'` is empty).
- Method: every claim checked against the code. Where reading could not settle a claim, I built and ran it in `/tmp/step2b-validation/`, using the 2b.2 report's no-Python build (`/tmp/step2b2/nopy-mac/build`, configured `DOCLING_PDF_BUILD_PYTHON=OFF`, no Python include path) for flags and libraries. No repository file was changed except this one, and nothing was committed.

## Verdict

The review holds up. Two findings are real defects (1, 3); 3 is older than 2b, and nothing in 2b can trigger it. Finding 2 is a real gap in the proof, but the exit is met in substance. Findings 4 and 6 are small and real. Finding 5 is over-cautious. **2b can be approved after a small fix-up (items 1, 2, 4, 6 and the CI step).**

| # | Finding (Codex) | Class | Evidence | Minimal fix | When |
|---|---|---|---|---|---|
| 1 | Cancellation test lost its ordering; it can race | **LEGITIMATE** | See §1. Reproduced: the unchanged test failed **8/1000** and **3/1000** runs at 48 parallel processes (`terminating due to uncaught exception … Cannot unload documents while another unload is in progress`), 0/300 serial. A 200 ms delay before `unload_document` makes it fail every time (rc 134). It fails loudly; it never passes vacuously. | A test seam: a no-op CRTP hook `on_unload_joining()` in `join_workers_for_unload`, after `lock.unlock()`; the test's helper waits on it (§1). Prototype: the delayed variant passes; **0/2000** failures under the same load | **now** |
| 2 | No-Python proof does not compile the moved engine classes | **LEGITIMATE-MINOR** (gap in the proof; exit met in substance) | Only `app/pybind_parse.cpp:10-11` and `src/pybind/{edit_bindings,pdf_reader,pdf_writer}.h` include `docling_threaded_parser.h`, `docling_threaded_renderer.h` and `docling_editor.h`; no OFF-path target does (`git grep`; `tests/cpp/test_threaded_cancellation.cpp:11` includes only the base). In scratch, all three compile with the OFF build's flags (`-fsyntax-only`, rc 0; `-H` lists 0 python/pybind11 headers), and a binary that constructs a `docling_threaded_parser` and a `docling_editor` links and runs with 0 libpython entries (`otool -L`) and 0 `_Py` symbols (`nm`) | Codex's behavioural smoke test is more than this needs: span ownership is a single copy into a `shared_ptr<string>` (`docling_threaded_base.h:379-387`), and 3b's ASan C test exercises it. Add the three `#include`s, with a one-line comment, to `tests/cpp/test_threaded_cancellation.cpp` as a compile guard. Checked in scratch: it builds (+~15 s at -O2) and passes | **now** (3 lines; it guards the step's exit) |
| 3 | Resource *data* initialisation is not thread-safe | **LEGITIMATE**, but **pre-existing and unreachable in 2b** | `pdf_resource<PAGE_FONT>::initialise` (`src/parse/pdf_resources/page_font.h:362-427`) fills process-wide statics (`:238-241`) behind plain `bool initialized` flags (`page_font/glyphs.h:45,123,160`; same in `font_cids.h:100`, `encodings.h:44`, `base_fonts.h:191`). Nothing in 2b changed this: the base constructor called it before 2b as well, and the files are unchanged since `b16da41`/2a. **Not a regression for Python:** the constructors still run with the GIL held (`app/pybind_parse.cpp:970,1285`, `edit_bindings.h:134` have no `gil_scoped_release`), and the module is not free-threaded (no `gil_not_used`). After the first initialisation, later calls only read and return early. 2b makes construction possible without Python for the first time; before it, the constructor called `PyImport_ImportModule`. **Reachable only by a native caller constructing two first engines at once.** No in-tree code does that: `run_scaling.cpp:1196` and the probes initialise on one thread. Confirmed with TSan in scratch: a parser and an editor constructed on two threads give `ThreadSanitizer: data race` in the `unordered_map` rehash | A static mutex as the first statement of `pdf_resource<PAGE_FONT>::initialise` (the existing flags then make later calls cheap), plus "startup only" on `resource_utils::set_resources_dir` (`src/resources.h:35`). The two-thread cold-start test is worth having only where it runs under TSan | **3b** (C ABI): it brings the first native multi-threaded caller, and its `lib`/`parser` construction is where this must hold. Record it in the ledger now so 3b picks it up. Doing the 2-line mutex in the fix-up is also fine; it is the host's call |
| 4 | `ENVIRONMENT_MODIFICATION` needs CMake 3.22; the floor is 3.12 | **LEGITIMATE-MINOR** | `CMakeLists.txt:262` vs `:2`. CMake < 3.22 ignores the property silently. `resource_lookup_library` then fails only if the user has `DOCLING_PDF_RESOURCES` exported, and with its own clear message (`tests/cpp/test_resource_lookup.cpp:54-55`). The 3.12 floor is already untrue: `FetchContent_MakeAvailable` (`cmake/extlib_blend2d.cmake:67`) needs 3.14, the lcms2 sub-build 3.15, `pyproject.toml:48` 3.27. Ubuntu 22.04's 3.22.1 is fine | `ENVIRONMENT "DOCLING_PDF_RESOURCES="`: empty already counts as unset (`src/parse/utils/utf8_path.h:36,40`). A one-token swap, no cost | **now** (free); if skipped, nothing supported breaks. The stale floor itself is out of scope |
| 5 | Published reproduction commands lack the variable | **OVER-CAUTIOUS** | The pages record **docling-parse 7.26.0** at `source_revision a738a81…` (`docs/performance_benchmarks/bo767/amd-ryzen-7-9800x3d-8-core-processor/provenance.json:83`, `index.md:30`). At that revision `ROOT_PATH` existed and the commands work. `index.md` is pinned by digest: `shasum -a 256 index.md` = `00e6a3bb…` = `publication.json` `files["index.md"]`, and `scripts/tools/update_performance_docs.py:132-134` checks it in CI's first step (`checks.yml:20`). A hand edit also has to rewrite the manifests. The generator is already fixed (`run_performance_report.py:1251-1254`), and so is `scripts/benchmarking/README.md` | None now. Pages regenerated from 3a's baseline refresh get the `export` line from the generator | **3a** (comes free) |
| 6 | `cibuildwheel --platforms linux` is invalid | **LEGITIMATE-MINOR** | `docs/plans/standalone-multilanguage-bindings.md:410`. `uvx --offline cibuildwheel --platforms linux --print-build-identifiers` prints `error: unrecognized arguments: --platforms`; the help shows `--platform {auto,linux,macos,windows,pyodide,android,ios}` | `--platforms` → `--platform` | **now** (host docs commit) |
| CI | Make the threaded-test step `DOCLING_PDF_BUILD_PYTHON=OFF`, in its own build directory, running all of ctest | **LEGITIMATE**, sized right | `checks.yml:83-91` configures with Python, builds only `--target threaded_cancellation` and runs `-R '^threaded_cancellation$'`, so `resource_lookup_env/library` never run in CI and nothing guards the 2b exit on Linux. `CMAKE_DISABLE_FIND_PACKAGE_pybind11=ON` really turns a stray `find_package(pybind11 CONFIG REQUIRED)` into a configure error (scratch: `A REQUIRED package cannot be disabled`) | See §CI | **now**, with finding 1 fixed first, or CI inherits a known ~0.5 % flake |

## 1. Finding 1 in detail

`cancel_wakes_reader_and_unload_unlocks_while_joining` (`tests/cpp/test_threaded_cancellation.cpp:93-135`):

- The helper starts at `:119`; the main thread then calls `unload_document` at `:131`. Before 2b, the helper began with `pybind11::gil_scoped_acquire` (`a3fb8c4:tests/cpp/test_threaded_cancellation.cpp:121`), and the main thread held the GIL. The core's `join_workers` released the GIL (`a3fb8c4:src/pybind/docling_threaded_base.h:272`) only after `unloading = true` and `lock.unlock()` (`:715`). That made "main is inside the join" a precondition for every helper step. 2b removed both, so nothing orders the two threads now.
- **If the helper wins:** `scheduled_number_of_pages` and `has_tasks` pass without proving anything. Then the helper's `unload_all_documents` (`:124`) finds `unloading == false` and `tasks_remaining == 0` (cancel subtracted the claimed page, `docling_threaded_base.h:554-557`). It sets `unloading`, unlocks, and joins the worker (`:674-688`). That worker waits for `finish`, which only the helper releases, after the call returns (`:129`). The main thread's `unload_document` then throws `Cannot unload documents while another unload is in progress` (`:663-666`), and the exception escapes `main` to `std::terminate`. If it did not, the worker's `require` would time out after 5 s and call `std::exit(EXIT_FAILURE)`.
- **It never passes vacuously.** If the helper's `unload_all_documents` throws, it acquired the queue lock while the other unload was joining. That proves the property under test, even if the two checks before it ran early. The only outcomes are a pass or an abort, and the abort is what was observed.
- **Fix, checked in scratch** (`/tmp/step2b-validation/hook/`, `hooked*.cpp`). Production code, about 4 lines in `src/engine/docling_threaded_base.h`:

  ```cpp
  // protected:
  // Test seam: runs on the unloading thread after the lock is released, before the join.
  void on_unload_joining() {}
  // join_workers_for_unload, between lock.unlock() and join_workers():
  static_cast<Derived*>(this)->on_unload_joining();
  ```

  In the test, `gated_parser` gets `std::function<void()> unload_joining = [] {}; void on_unload_joining() { unload_joining(); }`. The case sets `parser.unload_joining = [&] { joining.release(); };`, and the helper's first statement is `require(joining.try_acquire_for(5s), "unload did not reach its join");`. The parser and renderer resolve to the base's no-op. No sleep is needed.
  - Fallback, if the host rejects a seam in production code: a ~100 ms sleep at the start of the helper with a `shortcut:` comment. It narrows the window but does not close it. I recommend the hook.
- A related issue the review did not raise, which needs no fix: in `destroy_with_full_result_queue` (`:184-187`), the helper now releases `finish` at once, so it no longer orders anything. Both orders still test "destroy with a full result queue does not hang". The GIL half moved to `tests/test_unit_threaded_cancellation.py:179-228` (unload and destroy, parser and renderer).

## 2. Finding 2: is the plan exit met?

The §14 2b exit says: "core and C++ tests configure, build and pass on a machine where CMake finds no Python". `docling_pdf_core` is an INTERFACE target (`CMakeLists.txt:189`), so it "builds" only through whatever compiles its headers. In the OFF build, that is `parse.h`, `render.h` and `docling_threaded_base.h`, but **not** the parser, renderer or editor classes. The literal exit is met. What the exit is meant to show, that these classes are Python-free, rests today on the `git grep` and my scratch compile and link. Nothing in the tree keeps it true. The 3-line include guard closes that gap at the right cost.

## 3. Finding 3: regression or pre-existing?

The defect is **pre-existing**. 2b makes it **newly reachable** for native code, but no code reaches it today. Could the editor and the threaded parser initialise at the same time in practice? From Python, no: both constructors hold the GIL. Once initialised, every later call only reads flags and returns, while the workers only read the tables. Natively, yes, and TSan confirms it, but only for code that does not exist until 3b. "Python previously serialised these constructors" is true, and it still does.

## CI recommendation

**Yes.** Change the existing step `checks.yml:83-91` in place; add no new job:

```yaml
      - name: Test the native core without Python
        if: matrix.python-version == '3.12'
        run: |
          cmake -S . -B build-native -DDOCLING_PDF_BUILD_PYTHON=OFF -DDOCLING_PDF_BUILD_THREADED_TESTS=ON \
            -DCMAKE_DISABLE_FIND_PACKAGE_pybind11=ON -DCMAKE_DISABLE_FIND_PACKAGE_Python=ON
          cmake --build build-native --target threaded_cancellation resource_lookup --parallel 4
          ctest --test-dir build-native --no-tests=error --output-on-failure
```

- **Cost:** one matrix leg. The new build directory rebuilds the bundled ExternalProject and FetchContent dependencies (qpdf, Blend2D, FreeType and the rest), about 5-10 min on a 4-vCPU runner, plus the 2 small test binaries. The YAML change is a few lines.
- **Why its own directory:** it keeps the configure fresh, so it proves something. It does not cost a local cache, as D9 feared, because CI is ephemeral.
- **Why not more:** the other OFF test groups (memory probe, Blend2D, structure) add build time without guarding the exit. A container job is not needed.
- **Caveat:** CI has never run (Q16), so the change is unverified until a push. Before committing, run the same three commands locally, on macOS or the 2b.2 arm64 Ubuntu container, and record the result in the fix-up report. Fix finding 1 first.

## Did the review miss anything important?

Nothing that needs a fix. Checked in addition:

- The binding's span is built from a `pybind11::bytes` that lives across the synchronous copy (`app/pybind_parse.cpp` `read_bytes_io` + `std::as_bytes(std::span(view))`).
- The `delete_without_gil` holder covers destruction for both engines.
- `unload_all_documents` has the GIL guard; its GIL release is untested, as Codex noted. That is low value, because `unload` and destroy share the same guard class.
- The finalizing check is kept.

The destroy-test observation in §1 is the only addition, and it needs no change.

## Decisions only the user can make

None. Every item is host-decidable under the minimal-scope rule:
- whether to accept a 4-line test seam in `docling_threaded_base.h` (recommended) or a sleep;
- whether finding 3 goes to 3b (recommended) or into the fix-up;
- the CI edit. Q16 (whether and where to push) stays deferred and is not needed to make the edit.

## Proposed fix-up, in order

1. **Finding 1:** the `on_unload_joining()` seam in `src/engine/docling_threaded_base.h` and the helper waiting on it in `tests/cpp/test_threaded_cancellation.cpp`. Check: a temporary sleep before `unload_document` still passes (then remove it); a parallel stress loop (e.g. 1000 runs at `-P 48`) shows 0 failures.
2. **Finding 2:** include `engine/docling_threaded_parser.h`, `docling_threaded_renderer.h` and `docling_editor.h` in `tests/cpp/test_threaded_cancellation.cpp`, with a one-line "compile guard" comment.
3. **Finding 4:** `CMakeLists.txt:262` → `ENVIRONMENT "DOCLING_PDF_RESOURCES="`. Check: `DOCLING_PDF_RESOURCES=/x ctest -R resource_lookup_library` passes.
4. **CI:** rewrite `checks.yml:83-91` as above. Run the three commands locally, with no Python on `PATH`, and get ctest 3/3.
5. Normal gates: a clean build, ctest (normal build) 11/11, pytest 1289/2/15, pre-commit. Then the Codex fix-up review, as for 1b and 2a.
6. **Host docs commit:** plan §13.5:410 `--platforms` → `--platform` (finding 6). Add a ledger entry that carries finding 3 into 3b's scope (mutex in `pdf_resource<PAGE_FONT>::initialise`, `set_resources_dir` startup-only, a two-thread cold-start check under TSan) and finding 5 to 3a's regenerated pages.

Scratch evidence: `/tmp/step2b-validation/`. `orig.cpp` is the unchanged test; `delayed.cpp` adds the injected preemption; `hook/` and `hooked*.cpp` are the prototype fix; `guard.cpp` is finding 2's include guard; `hdrs.cpp` is the syntax check; `coldstart.cpp` is the TSan race; `cm/` is the DISABLE+REQUIRED check.
