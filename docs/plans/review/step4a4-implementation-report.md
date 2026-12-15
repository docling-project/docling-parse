# Step 4a.4 implementation report: Rust crates and the final checks of step 4a

Base `025e78c` (tree clean). Inputs: L65, L64, L63, L62 (b) and (3), L60 (A4, A6, A7), L54, L42, L40 (they override
the scoping report where they differ); `review/step4a-scoping.md` §3.1, §4, §5–§7 (b14); the 4a.2 and 4a.3 reports;
`include/docling_pdf.h`, `docs/api/spec.md`, `tests/conformance/slice.tsv`, `tests/c/c_consumer.c`, `checks.yml`;
plan §9.4. Routes: macOS arm64 (Apple M3 Max); an ephemeral `ubuntu:noble` arm64 container; one RHEL system-library
replay in `quay.io/centos/centos:stream10` arm64 (run twice, §5.3). **MSVC: not verified** (A7). No x86-64.

**Verdict: done.** `rust/` holds `docling-pdf-sys` (committed bindgen output) and the safe `docling-pdf` crate. All
80 TSV rows pass in Rust on macOS (stable 1.100.1 and MSRV 1.75), on Ubuntu (rustc 1.75) and against the RHEL
system build (rustc 1.99.1). The final checks of all of 4a pass on every route. Two items came out of them. The RHEL
replay failed the `page_error` row (a 4a.2 fixture that qpdf 11 cannot recover), fixed test-side in `7e72aef`. And
the system-loguru question (b14) is answered: the log state is shared. No C ABI, C++ SDK, engine or `_native` source
change.

## 1. Commits

| Commit | Subject |
|---|---|
| `eef515a` | feat(rust): docling-pdf-sys and the safe docling-pdf crate over the C ABI (4a.4) |
| `9a2a92f` | ci(4a.4): cargo test of the Rust crates on stable and 1.75 against build-native |
| `5d220f0` | docs(4a.4): spec Rust column and §1.10 Rust conventions |
| `7e72aef` | test(4a.4): the page_error row on system qpdf 11 skips as the damaged-page tests do |
| `44edb91` | docs(4a.4): spec §1.7: the system-loguru build shares the log state (verified, b14) |
| (this report) | docs(4a.4): implementation report |

Every commit is by the configured user, with `-s` and the `Co-Authored-By` trailer. Each one built and passed its
directly affected tests before it was committed.

`git diff --stat 025e78c..44edb91`:

```text
 .github/workflows/checks.yml           |  11 +
 docs/api/spec.md                       | 219 ++++++----
 rust/Cargo.lock                        |  14 +
 rust/Cargo.toml                        |  11 +
 rust/docling-pdf-sys/Cargo.toml        |  11 +
 rust/docling-pdf-sys/bindgen.sh        |  11 +
 rust/docling-pdf-sys/build.rs          |  21 +
 rust/docling-pdf-sys/src/bindings.rs   | 469 +++++++++++++++++++++ (generated)
 rust/docling-pdf-sys/src/lib.rs        |   7 +
 rust/docling-pdf/Cargo.toml            |  13 +
 rust/docling-pdf/build.rs              |  10 +
 rust/docling-pdf/src/error.rs          | 125 ++++++
 rust/docling-pdf/src/handle.rs         |  65 +++
 rust/docling-pdf/src/lib.rs            | 194 +++++++++
 rust/docling-pdf/src/page.rs           | 456 +++++++++++++++++++++
 rust/docling-pdf/src/run.rs            | 383 +++++++++++++++++
 rust/docling-pdf/tests/conformance.rs  | 724 +++++++++++++++++++++++++++++++++
 rust/docling-pdf/tests/log_callback.rs |  52 +++
 rust/docling-pdf/tests/threads.rs      | 131 ++++++
 tests/test_unit_native_conformance.py  |  11 +-
 20 files changed, 2848 insertions(+), 90 deletions(-)
```

Hand-written Rust: about 1,220 lines in the crates (with docs) and 900 in tests; the bindings are generated. Nothing was
deleted.

## 2. The Rust surface

**Workspace** `rust/Cargo.toml`: edition 2021, `rust-version = "1.75"`, `publish = false` (crates.io is 5c), version
8.0.0. **Zero third-party dependencies.** `Cargo.lock` is committed; cargo 1.100 writes lockfile version 3 for this
MSRV, so 1.75 reads it. `rust/target/` is ignored by the existing `target/` rule. `MANIFEST.in` does not include
`rust/`, so the sdist is unchanged.

**`docling-pdf-sys`.**
- `links = "docling_pdf"`. `src/bindings.rs` is bindgen output and is committed.
- `bindgen.sh` regenerates it with `--rust-target 1.68` (the highest target the pinned bindgen 0.66.1 knows that is at
  or below 1.75), the allowlists `dpdf_.*` (functions, types) and `DPDF_.*` (vars), and
  `--default-macro-constant-type signed`, so the constants are `i32` like `dpdf_status`.
- Fixed-width C types map to `i64`/`u64`/`i32` and `size_t` to `usize`, so the output is the same on every platform.
- The generated layout tests check `dpdf_column_t` (32 bytes) and `dpdf_span_t` (16 bytes).
- `build.rs` requires `DOCLING_PDF_LIB_DIR`. If it is unset or not a directory, the build panics with a message that
  names the variable (shown in §5.2). Otherwise it emits `rustc-link-search`, `rustc-link-lib=dylib=docling_pdf` and
  `cargo:lib_dir`, plus an rpath for its own layout tests (D8).

**`docling-pdf`** (safe; `build.rs` reads `DEP_DOCLING_PDF_LIB_DIR` and adds `-Wl,-rpath` for its own tests, not on
Windows):

| Item | Shape | Markers |
|---|---|---|
| library | `abi_version() -> u32`; `set_log_level(LogLevel)`; `set_resources_dir(impl AsRef<Path>)`; `set_log_callback(Option<LogCallback>)` with `LogCallback = Box<dyn Fn(LogLevel, &str) + Send + Sync>`; `page_count(&Source) -> Result<i32>` | — |
| `Error` | `{ kind: ErrorKind, message: String, page_number: Option<i32>, password_supplied: Option<bool> }`, `Display`, `std::error::Error`; `Result<T> = Result<T, Error>`. `ErrorKind` has one variant per C status (`Password` … `Internal`; `Closed` is never produced) | `Send + Sync`, `Clone` |
| `Source` | `from_file(impl AsRef<Path>, Option<&str>)`, `from_bytes(&[u8], Option<&str>)` | `Clone + Send + Sync` |
| `Parser` | `new(ParserOptions)` (`threads` 4, `max_pending_results` 32 by `Default`); `load(&Source) -> DocumentId`, `unload`, `page_count`, `run(&[PageRequest]) -> Run` | `Send` (not `Sync`, not `Clone`) |
| `PageRequest` | `all(doc)`, `range(doc, first, last)`, `pages(doc, &[i32])`, `.renderable(bool)`, `document()` | value |
| `Run` | `impl Iterator<Item = Result<PageResult>>` by `&mut`, `FusedIterator`; `total()`, `cancel()`, `cancel_document(doc)`, `canceller()`; `Drop` cancels, then releases | `Send` (not `Sync`, not `Clone`) |
| `Canceller` | `cancel()`, `cancel_document(doc)`; retains the run | `Clone + Send + Sync` |
| `PageResult` | `document()`, `page_number()`, `page() -> Result<&Page, &Error>`, `into_page()`, `error()` | `Send` |
| `Page` | `number()`, `is_renderable()`, `cells(CellKind)`, `shapes()`, `render(f64) -> Image`, `intersects(Rect, ContentMask)` | `Send` only: not `Sync`, not `Clone` |
| `CellTable`, `ShapeTable` | `len()`, `column::<T: Element>(field)`; `r_x0()` … `r_y3()`, `rendering_mode()`, `left_to_right()`, `text()`; shapes `x()`, `y()` | `Clone + Send + Sync` |
| `Column<T>` (`f64`, `i32`, `u8`) | `len()`, `stride()`, `get(i) -> Option<T>`, `iter()`, `is_contiguous()`, `as_slice() -> Option<&[T]>` | `Clone + Send + Sync`; retains its table |
| `TextColumn`, `SpanColumn` | `get(i) -> Result<&str>` (UTF-8 checked) / `Option<&[f64]>`, `iter()` | `Clone + Send + Sync`; retain their table |
| `Image` | `width()`, `height()`, `stride()`, `format() -> PixelFormat::Rgba8`, `pixels() -> &[u8]` | `Clone + Send + Sync` |

**Handles.** A generic private `Handle<T>`: `Clone` = `dpdf_*_retain`, `Drop` = `dpdf_*_release`. It is neither
`Send` nor `Sync`, so each wrapper states its own markers with `unsafe impl`. Every create and open call checks
`dpdf_abi_version() == DPDF_ABI_VERSION` first.

## 3. How the requirements are implemented, and which test proves each

| Requirement | Implementation | Proof |
|---|---|---|
| **L62 (b)** iteration by `&mut`, one consumer | `impl Iterator for Run` (`next(&mut self)`); no `Iterator for &Run`; `Run` is not `Sync` | `compile_fail` doctest `sync::<Run>()` (E0277); every contract row iterates `&mut run` |
| **L62 (b)** `Canceller` (`Clone + Send + Sync`, cancel only) | holds a retained run handle; `cancel` and `cancel_document` call the C functions, which may run from any thread (spec §1.4) | `tests/threads.rs::run_consumed_on_one_thread_cancelled_from_others`. One worker and 5,000 pages (1,000 loads of `pages.pdf`). The run is consumed on a spawned thread (`Run: Send`), and two other threads cancel through `&Canceller` (`Sync`) once the first page has arrived. The iteration ends quietly with 1 of 5,000 pages (3 runs), and `next()` stays `None`. **Bite:** with `Canceller::cancel` a no-op, the test fails: "5000 of 5000 pages: the cancel came too late". The `cancel_run`, `cancel_document` and `detached cancel` rows also call the canceller. |
| **L62 (b)** `Page` is `Send` without `Clone` | `unsafe impl Send` only | `markers` (`send::<Page>()`); `compile_fail` `sync::<Page>()` and `clone::<Page>()` (E0277); `pages_tables_and_columns_cross_threads` moves a page to another thread and reads one table from four threads |
| other markers (§4.4) | `Source`, tables, columns, `Image`: `Send + Sync`; `Parser`: `Send` | `markers`; `compile_fail` `sync::<Parser>()` |
| **A4** a cancelled run ends quietly | `DPDF_RUN_CANCELLED` (and `DONE`) → `None`; FATAL → one `Err`, then the iterator is fused | `cancel_run` row (`next()` is `None` twice, no error); `detached next` (the old handle stays `None`); the canceller test |
| **Borrowing rule** (L54) | slices, `&str` rows and pixels borrow from the column or image object (`&self` lifetimes), which retains its owner | `compile_fail` doctests: `page.cells(..)?.r_x0()?.as_slice()`, `…text()?.get(0)?` and `page.render(1.0)?.pixels()` used after their statement (E0716 each), next to a compiling twin that keeps the column. The `view_after_release` row reads a column and a text column after the table, page, run, parser and source are dropped (stronger than C, which keeps the table) |
| `as_slice` only for contiguous descriptors | `Some` when `stride == size_of::<T>()` and aligned (or empty) | `column` row: the strided `r_x0` gives `is_contiguous() == false`, `as_slice() == None` |
| errors | `Error::take` copies category, message and page and releases the C error; `password_supplied` is filled on `Password` from `dpdf_source_has_password` (load, `page_count`) | every error row; the runner's `status()` asserts a non-empty message and `password_supplied.is_some()` exactly for `Password`; the `load_error`/`page_count_source` rows on `encrypted.pdf` check it is `false` without and `true` with a password |
| log callback: no Rust lock in the trampoline, `catch_unwind` (§3.1) | the boxed closure is `user_data`; the setter is serialised by its own mutex, registers the new box, then frees the old box after `dpdf_set_log_callback` returns; the trampoline only reads `user_data` and wraps the call in `catch_unwind` | `tests/log_callback.rs`: a panicking callback is called, the panic is caught, and `page_count` returns 2. Then 500 set/unset cycles race four threads that log through the callback. **Bite:** taking the setter's mutex in the trampoline hangs the test (killed after 60 s): set → Rust mutex → loguru `s_mutex` against worker → `s_mutex` → Rust mutex. The `log_callback` row checks that records at the level are delivered and none after unset |
| conformance (§4.5) | `tests/conformance.rs`: one `#[test]` runs every row in file order (shared process state), compares page lists sorted (L62 (1)) and reports each failing row | 80 rows, 0 failures on every route (§5). **Bite:** `.renderable()` as a no-op makes 5 rows fail (render ×2, pixel ×2, `request_renderable`) |

**Rows that do not apply to Rust** (spec §10). `log_level 9`: a `LogLevel` cannot hold 9, so the runner only checks
that the row expects `invalid_argument`. C++'s `closed` check (no row) does not apply either: ownership makes a closed
handle unrepresentable. No TSV verb was added (L63 rule 1), and there is no corpus check in Rust.

**One addition beyond the scoping report: the shared call lock (D2).** `Parser` and each of its `Run`s share an
`Arc<Mutex<()>>` taken around `dpdf_parser_load`/`unload`/`page_count`/`run_create` and `dpdf_run_next`. `cancel*`
does not take it, and neither does `Drop`, where the last release may come from any thread. Without it the crate
would be unsound: `Run: Send` lets safe code call the parser on one thread while the run's `next` runs on another,
which spec §1.4 calls a caller error. In C, `dpdf_run_next` calls `engine.next()` outside the bookkeeping mutex,
while `dpdf_parser_load`'s `detach_terminal_run` calls `engine.next()` and `end_run()` under it. The cost is that
`std::sync::Mutex` is not fair: a parser call from another thread can wait until the run has been read. The first
version of the canceller test showed this, because a load there waited for the whole run. That is the spec's
one-thread-at-a-time rule. It does not deadlock, and it is documented in spec §1.10.

## 4. Deviations from the scoping report, the plan and the brief

| # | Scoping / brief | Built | Why |
|---|---|---|---|
| D1 | §4.4: handles drop = release | `Run`'s `Drop` calls `dpdf_run_cancel` first | A `Canceller` may hold the last reference. Without the cancel, dropping the consumer's `Run` would leave workers decoding. Python's `close()` does the same. On a finished or detached run it is a no-op (`detached release` row). |
| D2 | §4.4: no extra synchronisation | the parser/run call lock (§3) | soundness under `Run: Send` |
| D3 | C++ `DecodeOptions{renderable}` | builder `PageRequest::…(…).renderable(bool)` | Rust has no default arguments. 4b may add a `DecodeOptions` when more options come. |
| D4 | C++ `Image::pixels()` returns `Column<uint8_t>` | `pixels() -> &[u8]` borrowed from the image | the image retains itself; same borrowing rule |
| D5 | §4.4: `TextColumn::get -> Result<&str, Error>` | as scoped (out of range: `InvalidArgument`; bad UTF-8: `Internal`); scalar `Column::get` and `SpanColumn::get` return `Option` | std idiom for copies and slices |
| D6 | — | `ErrorKind` also has `Closed`, `Cancelled` and the three edit kinds | one variant per C status code, as C++/Python; `Closed` is never produced |
| D7 | §4.2: `--rust-target` at the MSRV | `--rust-target 1.68` | the highest bindgen 0.66.1 accepts at or below 1.75 |
| D8 | brief: the safe crate adds the rpath | the sys crate adds one too, for its own layout tests only | its test binary links `libdocling_pdf` and would not start without it (`rustc-link-arg` does not propagate) |
| D9 | §4.6: drift check in CI "if cheap" | local only (`bindgen.sh` in the Ubuntu container) | apt's `rustfmt` needs apt's `rustc`; the runner's rustup `rustfmt` would format differently and report false drift |
| D10 | `checks.yml` step: `cargo +1.75` | in the Ubuntu replay, plain `cargo` (apt rustc 1.75 is the MSRV; no rustup there) | A6: apt toolchain in the container. On macOS both `cargo +1.100.1` and `cargo +1.75.0` ran the step's commands. |
| D11 | A6: `brew install rustup`, then stable and 1.75 | toolchains installed **by version** (`1.100.1`, `1.75.0`, `--profile minimal`); `rustfmt`/`clippy` components on 1.100.1 | Homebrew's rustup uses the same `~/.rustup`, so installing the `stable` channel would have upgraded the old 1.88 toolchain in place. `~/.rustup/toolchains/stable-aarch64-apple-darwin` is still 1.88.0 and `settings.toml` is unchanged. |
| D12 | §4.4: `compile_fail` doctests | `compile_fail,E0716` / `E0277` | stable rustdoc does not check error codes (a wrong code still passed). Each snippet was compiled once in a scratch crate: E0716 ×3, E0277 ×4. |
| D13 | brief: one RHEL replay | two runs of the replay | the first failed at the unit tests (§5.3), so the regressions did not run; the second ran at `44edb91` after the fix |
| D14 | — | `7e72aef` changes `tests/test_unit_native_conformance.py` (not Rust) | a 4a.2 row blocked the RHEL job, an exit check (L42 b); see §6 |

## 5. Final checks of all of 4a (4a.1–4a.4)

Toolchains used: Homebrew rustup 1.29.3; macOS rustc/cargo **1.100.1** (stable on 2026-11-27) and **1.75.0**;
Ubuntu noble apt **rustc 1.75.0**, cargo 1.75.0, **bindgen 0.66.1**, rustfmt 1.7.0, libclang 18, GCC 13.3.0, CMake
3.28.3; CentOS Stream 10 **rustc/cargo 1.99.1** (RHEL package), GCC 14, system qpdf 11.8.

### 5.1 macOS arm64

| Check | Result | Baseline |
|---|---|---|
| `cargo +1.100.1 test --manifest-path rust/Cargo.toml --locked` (`DOCLING_PDF_LIB_DIR=/tmp/step3b1/build-native`, `DOCLING_PDF_RESOURCES=docling_pdf/pdf_resources`) | **16 passed, 0 failed**: conformance 80 rows 0 failures, threads 3, log_callback 1, layout 2, doctests 9 (7 compile_fail, 2 compile) | new |
| same with `cargo +1.75.0` (MSRV) | **16 passed, 0 failed**; 80 rows 0 failures | new |
| `cargo fmt --check`, `cargo clippy --all-targets` (1.100.1) | clean, 0 warnings | — |
| `uv run --no-sync pytest tests` (whole suite; installed modules fresh, see below) | **1387 passed, 2 failed, 15 skipped** of 1404 (26 min 56 s, peak RSS 10.1 GB) | 1350/2/15 of 1367 at the end of 3c |
| the 2 failures | `test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building[compatible-…]`, `[after-sync-…]` | the two known failures of every baseline |
| ctest `build-py` (Python on, C API on), rebuilt | **20/20** | 20/20 |
| ctest `build-native` (Python off, C API on), rebuilt | **12/12** | 12/12 |
| `uv run --no-sync pre-commit run --all-files` | **all passed** | green |
| exports of `build-native/libdocling_pdf.dylib` | 47 `_dpdf_*`, nothing else | — |

**Test count.** 1404 = 1281 unit tests (exactly 4a.3's 1265 + 2 + 14) + 123 others. The 3c baseline was 1246 unit +
121 others. The unit delta (+35) is 4a.1's −2, 4a.2's +31 rows and 4a.3's +6. The two extra non-unit tests were not
traced to a 4a commit: the only non-unit test file 4a touched is `test_regression_threaded_parse.py` (`e4eba43`), and
that commit adds no test. The corpus-side `tests/data/tools/test_groundtruth_diff.py` (4 tests) is a candidate.
`--no-sync` was used so `uv run` could not start a rebuild; nothing that triggers one has changed.

**Freshness (B29).** The installed `_native.cpython-315-darwin.so`, `libdocling_pdf.dylib` and `pdf_parsers` were built
at 13:10–13:11. The last commit to native sources (`src`, `app`, `include`, CMake, setup) is `1c26f99` at 12:42, and
4a.4 changed none, so the Python results come from the current code. `test_unit_native_conformance.py` was edited
(`7e72aef`) while the full suite ran. Its change only adds a skip gated on `DOCLING_PDF_TEST_SYSTEM_QPDF=11`, and the
file was rerun after the edit: 97 passed, and with the variable set `page_error` still passes, because bundled qpdf
loads the file.

### 5.2 Ubuntu noble arm64 container (`docker run --memory 12g --memory-swap 12g`)

Source: `git archive 5d220f0` (the same code as `44edb91` for everything this route checks; `7e72aef` and `44edb91`
touch only the skip and the spec). Script `session.sh`. The container was removed afterwards.

| Check | Result |
|---|---|
| `checks.yml` "Test the native core and the C ABI without Python", verbatim (no-Python CMake configure, the target list, `ctest --no-tests=error`) | **12/12** (`locale_numeric`, `page_finalization`, `c_consumer_comma_locale` skip, as on every earlier Linux run: no comma locale or corpus); C and C++ conformance **80 rows, 0 failures** |
| Linux export check of `libdocling_pdf.so` (`nm -D --defined-only`) | **47 global defined symbols, all `dpdf_*`, none other**. The list equals the 47 `DPDF_API` functions of `docling_pdf.h` (the 4a.2 report's "36 → 48" was off by one). `check_exports` passed |
| `checks.yml` Rust step with rustc 1.75 (MSRV) | **16 passed, 0 failed**; conformance **80 rows, 0 failures** |
| `DOCLING_PDF_LIB_DIR` unset | build error: "DOCLING_PDF_LIB_DIR is not set: point it at the directory that holds libdocling_pdf …" |
| bindgen regeneration (`bindgen.sh`, 0.66.1) and `diff` against the committed file | **no drift** |

### 5.3 RHEL system-library replay (`quay.io/centos/centos:stream10` arm64, `--memory 15g --memory-swap 15g`)

`ci-job.sh` was generated from `checks.yml`'s `rhel10-system-deps` job: each `run:` verbatim with its `env:`, under
`bash -e`, with `actions/checkout` replaced by `git archive`. The corpus came from an APFS clone of the local
`tests/data`, at the pinned revision (`.hf_revision` matches), bind-mounted, so nothing was downloaded. Nothing else
ran in the Docker VM. The extras (`extras.sh`) ran after the job. The container was removed after each run.

| Step | Run 1 (`5d220f0`) | Run 2 (`44edb91`) |
|---|---|---|
| system libraries, wheel with `USE_SYSTEM_DEPS=ON`, link check (`ldd` of libqpdf, libjpeg, libopenjp2, liblcms2, libfreetype, libz, libloguru in `pdf_parsers` and `libdocling_pdf.so`; no `QPDF::`) | ok | ok |
| `pytest tests/test_unit_*.py` | **1 failed**, 1254 passed, 26 skipped: `test_conformance_row[85-page_error]`, `DamagedError: … unable to find trailer dictionary while recovering damaged file` | **1254 passed, 27 skipped** (the row skips, §6) |
| `pytest tests/test_regression_threaded_parse.py` (alone) | not reached | **15 passed** (5 min 24 s) |
| `pytest tests/test_regression_parse.py` | not reached | **19 passed, 1 skipped** (12 min 56 s) |
| job wall time | 3 min | 22 min 8 s, exit 0 |

**b14, the shared-loguru question: shared.**
- `pdf_parsers`, `libdocling_pdf.so` and `_native` each resolve `libloguru.so.2 => /lib64/libloguru.so.2`.
- A probe (`loguru_probe.py`) sets a `_native` log callback at INFO and then loads a file through the legacy
  `DoclingThreadedPdfParser`. In this build **2 of the legacy parser's records reach the `_native` callback**; on
  macOS (bundled loguru) **0** do.
- So in the system build the level and the callbacks are process-wide, shared by both modules. Scoping §3.2 expected
  this, and it falsifies 3c scoping §1.6 for this build.
- Recorded in spec §1.7 (`44edb91`), with no engineering around it (as scoped).

**The C ABI in that build.** All 97 tests of `test_unit_native_conformance.py` ran: 96 passed and `page_error` skipped
under qpdf 11. The extras also built the Rust crates with RHEL's rustc 1.99.1 against the wheel's `libdocling_pdf.so`
and `pdf_resources` (`DOCLING_PDF_TEST_SYSTEM_QPDF=11`): **16 passed, 80 rows, 0 failures** (`page_error` skipped).
Run 1's extras, without the variable, failed only that row, as in Python.

## 6. Bugs and backlog candidates (L42 classification)

| Finding | Class | Action |
|---|---|---|
| The `page_error` row fails on the RHEL build. qpdf 11.8 cannot recover `damaged_page.pdf` (the file ends inside page 2's content stream), so the load fails before any page. The fixture uses the construction of `tests/test_unit_damaged_pages.py`, which skips the same case under `DOCLING_PDF_TEST_SYSTEM_QPDF=11` (L38, L41). | **introduced by 4a.2** (fixture); blocks the RHEL job (CI exit, L42 b) | **fixed** in `7e72aef`, test-side and minimal: the Python and Rust runners skip exactly when the variable is `11` and the message is qpdf's. Bundled builds still run the row. The C and C++ runners are not in that job and are unchanged. The row therefore has no system-qpdf coverage (B30 candidate: a damaged-page fixture that qpdf 11 recovers). |
| `_native`: `Parser` and `Run` have separate call mutexes, so Python can call `parser.load()` (GIL released) on one thread while another thread is inside `run.next()`. Spec §1.4 makes that a C caller error. In C, `detach_terminal_run` runs `engine.next()`/`end_run()` under the bookkeeping mutex while `dpdf_run_next` runs `engine.next()` outside it. | **introduced by 4a.3**, latent, **not reproduced** (found by reading while designing D2) | candidate: share one call mutex between a Python parser and its runs (as Rust does), or state the rule in spec §1.9 |
| In the system-loguru build the log level and callbacks are shared by `pdf_parsers` and `libdocling_pdf`: the legacy parser's `loglevel` and records reach the new API's state. | pre-existing (3c), now verified | spec §1.7 records it; it goes away with the pybind11 module in 5b |
| The 4a.2 report says the C ABI went from "36 → 48" `dpdf_*`; there are 47 (header and exports agree) | report error, 4a.2 | none |
| Rancher Desktop does not share the Mac's `/tmp` with containers (a mount there is empty in the container) | environment | used a directory under `/Users`, then removed it |

No critical bug was found. Nothing was deleted, so there are no deletion proposals.

## 7. Not verified

- **MSVC / Windows** (A7): neither the crates nor the import-library linking (`build.rs` emits no rpath on Windows)
  was tried. **x86-64**: not run. **CI**: not run (Q16); the new `checks.yml` step was replayed on macOS (both
  toolchains) and in the Ubuntu container (rustc 1.75).
- The Rust crates were not run under a sanitizer. The C ABI's TSan and ASan evidence is 4a.2's; Rust adds no unsafe
  sharing beyond the markers above. The soundness argument for D2 is by reading; no race was reproduced without the
  lock.
- The canceller test cannot guarantee that the consumer is blocked inside `next` at the moment of the cancel. It
  showed 1 of 5,000 pages delivered, consistent with a blocked consumer. C++'s `run_lifecycle` is the TSan proof of
  that path.
- The bindgen drift check runs only where bindgen 0.66.1 is installed (the Ubuntu container), not in CI (D9).
- The two extra non-unit tests in the macOS count (§5.1) were not traced.
- Installed builds (`find_package`, pkg-config), vendored source and crates.io publishing are 5c.
