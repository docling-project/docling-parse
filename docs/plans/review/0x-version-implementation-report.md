# The 0.x version step: implementation report

Scope: L312 (2), L290 (a), (b'), (c), L285 (1), L209, L21. Branch `docling-pdf`, three commits, not pushed. No
output changed: the only reference that changed is the conformance version row, and only in its version string.

## Commit 1, the version strings (`3d8f226`)

`build: version 0.1.0, the first release is 0.x (L290, L312)`. 12 files, 13 lines, each `8.0.0` → `0.1.0`:

| File | What |
|---|---|
| `CMakeLists.txt:4` | `project(docling_pdf VERSION 0.1.0 …)`, which feeds `DPDF_VERSION`, so `dpdf_version()` |
| `pyproject.toml:3` | the package version |
| `uv.lock:726` | the `docling-pdf` entry only, edited by hand; `uv lock --check` agrees (114 packages resolved, nothing else moves) |
| `rust/Cargo.toml:6` | the workspace version |
| `rust/docling-pdf/Cargo.toml:13` | the `docling-pdf-sys` dependency version |
| `rust/Cargo.lock:7`, `:14` | the two crates only, by hand; `cargo test --locked` accepts it |
| `include/docling_pdf.h:301` | the `dpdf_version()` comment |
| `src/python/native.cpp:983`, `docling_pdf/_native.pyi:323` | the `version()` docstring and its stub |
| `rust/docling-pdf/src/lib.rs:111` | the `version()` doc |
| `tests/conformance/slice.tsv:6` | the `version` row's expected value |
| `README.md:392` | the `docling-pdf --version` example: `docling-pdf 0.1.0 (ABI 0)` |

Not changed: `pyproject.toml:69` and `uv.lock:791` (`python-semantic-release … <8.0.0`, another package's version);
the benchmark pages and their provenance (`docs/performance_benchmarks*`, `docs/quality_benchmarks*`), which stay as
measured (L312 (2)); the ledger, the host prompt and the review records, which are history. No test other than the
`version` row states the version: `tests/test_unit_cli.py::test_version`, the entry-point test and
`test_version_is_the_package_version` compare with `docling_pdf.__version__` or the installed metadata.

The release tool needs nothing: `[tool.semantic_release]` has `version_source = "tag_only"` (`pyproject.toml:180`),
so the `version` field is not its input; per L290 (c) the first release is tagged `v0.1.0` by hand and the tool counts
on from there.

## Commit 2, the wording (`dbcda7c`)

`docs: the first release is 0.1.0, ABI 1 is frozen at 1.0.0 (L290, L312)`. Comments and docs only, 9 files.

### "ABI 1" and freeze sites

| Site | Decision | Why |
|---|---|---|
| `docs/api/spec.md:3` status line, "UNFROZEN until 5c" | changed: "UNFROZEN until `1.0.0` (ABI 1). ABI version 0 in every 0.x release (§1.6)." | "5c" (now 5d) is the first release |
| `docs/api/spec.md:21-23`, "Until the freeze (5c)" | changed: "(ABI 1, `1.0.0`)"; ABI 0 also cannot tell two 0.x minors apart; points to §1.6 | same |
| `docs/api/spec.md` §1.6, new first bullet "The 0.x releases" | added | L290 (b') in a few sentences: ABI `0` in every 0.x release; the rules of §1.6 apply within one 0.x minor ("within ABI 1" reads also "within one 0.x minor"); a new minor may break the ABI; the per-minor library file name (packaging step) is the guard, L312; wheels bundle their own library. No new mechanism |
| §1.6 "within ABI 1" ×6 (output, input and other sets, tables and JSON reads) | kept | they state what may grow in a compatible release; the new bullet extends them to one 0.x minor |
| §1.6 "frozen with ABI 1 as this section … describe them" | kept, "(`1.0.0`)" added | could be read as the first release |
| §1.6 "may change after the freeze" (provisional) | kept | true at any time; provisional items may change also after `1.0.0` |
| §1.6 `DPDF_ABI_VERSION` "0 means unfrozen" | kept, "(every 0.x release)" added | |
| §1.6 private entry "outside ABI 1 and the freeze baseline" | kept | says "no stability promise", true at any version |
| §11 Classes "core (frozen with ABI 1)" | kept, ", `1.0.0`" added | could be read as the first release |
| §11 "may change after the freeze", "Shim (frozen, …)" | kept | as §1.6 |
| spec "not frozen" (message texts), "frozen with what they measure" (timing steps), "never frozen" | kept | not the ABI freeze |
| `include/docling_pdf.h:4-9` status comment | changed: "DPDF_ABI_VERSION 0 in every 0.x release; within one 0.x minor the rules of spec §1.6 apply"; "frozen with ABI 1 (1.0.0)" | could be read as the first release |
| `include/docling_pdf.h:30` "0 = unfrozen" | kept | true |
| `include/docling_pdf.hpp:6-9` status comment | changed as the C header | same |
| `src/capi/docling_pdf_private.h:5` "outside ABI 1 and the freeze baseline" | kept | as the spec's private entry |
| `src/python/native.cpp:68` "may grow within ABI 1" | changed: "within a 0.x minor and within ABI 1 (spec §1.6)" | the rule holds from `0.1.0` on |
| `src/python/native.cpp:753` "unfrozen" | kept | true |
| `rust/docling-pdf/src/info.rs:58`, `page.rs:830`, `:1076`, `:1105` "(Q94: … may grow within ABI 1)" | changed: "within a 0.x minor and within ABI 1" | as `native.cpp` |
| `rust/docling-pdf/src/lib.rs:106` "(`0`: unfrozen until 5c)" | changed: "until `1.0.0`" | "5c" was the first release |
| "Provisional / PROVISIONAL: may change after the ABI freeze (spec §1.6)": 36 in `native.cpp`, 36 in `_native.pyi`, 38 in `docling_pdf.hpp`, 38 in `editor.rs`, 3 in `pdf_editor.py` | kept | true under any reading; changing 151 lines (and the stubs that mirror the docstrings) buys nothing |
| plan :26 "Editor in ABI 1 (L187)" | kept, note "_(L290: ABI 1 is frozen at `1.0.0`; within one 0.x minor its rules apply already)_" | the plan's inline-amendment style |
| plan :54 "complete before the ABI 1 freeze" | kept, note "_(L290: the first release, `0.1.0` (5d), keeps the 0.x rules of spec §1.6; the ABI 1 freeze moves to `1.0.0`)_" | |
| plan :128, :131, :139 "the freeze list", "The ABI 1 freeze list" (5c part 3, done) | kept | a record of done work; the list is the classes of §1.6/§11 |
| plan :153 "4.7 … the v7→v8 migration notes" | kept, note "_(L290: docling-parse 7.x → docling-pdf 0.1)_" | |
| plan :154 "README rewrite after the ABI 1 freeze (L209)" | kept, note "_(L312: since L290, read "with the `0.1.0` release", still in 5d)_" | L312 (2) |
| plan :160 "4.9: freeze ABI 1 …, the 8.0.0 version and the v7 tags (Q15)" | kept, note on L290 (a)-(c) and L312 (1) | |
| plan :200 §2 Version row "`8.0.0`" | `8.0.0` struck through like the original `0.1.0`, new **`0.1.0`** with "_(L285, L290: …)_" | the row states the current version |

### README

Only the migration section (L21's entry), as L290 (c) says: the heading is now "docling-parse 7.x -> docling-pdf
0.1 migration" (the README's `->` style); "v8 renames" → "docling-pdf 0.1 renames", "The v7 dictionary reads" →
"The 7.x dictionary reads", "v7 switched … v8 leaves it" → "7.x switched … 0.1 leaves it", "(v7 supported 3.10)" →
"(7.x supported 3.10)". One sentence of the "v6 -> v7" section below it also named v8 ("Both configs went with the
legacy parser in v8"): now "in docling-pdf 0.1", so no reference to a v8 is left. Nothing else; the rewrite stays in
5d (L209). `README.md:35` "unfrozen until docling-pdf v1" was left: it is right (`1.0.0`).

## Commands and counts

Build in `/tmp/step0x/build` (the configure of `cli-implementation-report.md`, Python on, threaded tests on;
`make -j10`), package copy `/tmp/step0x/pkg` (the CLI report's `pkg.sh`, plus the build's `docling-pdf` binary).

Per commit (both commits):

- native and Python module build: clean; `docling-pdf --version` prints `docling-pdf 0.1.0 (ABI 0)`;
- `DOCLING_PDF_CLI=/tmp/step0x/build/docling-pdf DOCLING_PDF_RESOURCES=<repo>/docling_pdf/pdf_resources
  PYTHONPATH=/tmp/step0x/pkg .venv/bin/pytest --import-mode=append tests/test_unit_cli.py
  tests/test_unit_cli_entry_point.py tests/test_unit_native_conformance.py -k "version or cli or entry_point"`:
  180 passed;
- `UV_NO_SYNC=1 uv run pre-commit run --files <the commit's files>`: all passed;
- commit 1 also: ctest `c_consumer`, `c_consumer_comma_locale`, `sdk_conformance`, `cli_version`: 4 of 4; Rust
  `cargo test --locked --test conformance`: passed.

At the end, once (on commit 2):

- C runner: 1289 rows, 0 failures; comma-locale C: 1289 rows, 0 failures; C++: 1289 rows + closed, 0 failures; Rust:
  1289 rows, 0 failures (6 inputs Rust's types refuse; 26 rows C and C++ only);
- `cargo test --locked` (`PATH` with the 1.100.1 toolchain, `DOCLING_PDF_LIB_DIR=/tmp/step0x/build`,
  `CARGO_TARGET_DIR=/tmp/step0x/cargo-target`): 30 passed, 0 failed;
- ctest `-j1`: 17 of 17 passed;
- full Python suite (`.venv/bin/pytest -q --import-mode=append -p no:cacheprovider tests`, same environment as
  above, so the suite imports the package copy, the build of commit 2; 10 min 39 s): 3086 passed, 30 skipped, 3
  failed. Two are the known launcher-cache failures
  (`test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building`, the `compatible` and
  `after-sync` cases). The third, `test_unit_resource_lookup.py::test_assets_beside_the_native_module`, comes from
  the run's environment: it expects the assets beside the imported module, while `DOCLING_PDF_RESOURCES` points to
  the repo's copy. Rerun without `DOCLING_PDF_RESOURCES` and `PYTHONPATH` (the in-tree module): 2 of 2 passed;
- `UV_NO_SYNC=1 uv run pre-commit run --all-files`: all hooks passed.

## Notes

- **The editable install was re-synced.** `test_version_is_the_package_version` compares the module's version with
  the installed metadata, which was `8.0.0` in the `.venv`. `uv run --frozen` re-synced the editable project to
  `0.1.0`; that rebuilt the in-tree `docling_pdf/_native…so`, `libdocling_pdf.dylib` and `docling-pdf` from commit 1's
  sources (the normal editable build, not a copy). Any `uv run` would have done the same after the `pyproject.toml`
  change. The previous binaries are in `/tmp/step0x/intree-backup`.
- **Left as is (out of scope, for the owner or 5d):** the plan's "only the crash fixes before v1" (`:28`, L188),
  where "v1" was written for the first release; the spec's "not published until 5c" (§1.10, `:510`), which uses the
  old step name. The README's other stale parts are 5d's rewrite (L209).
- **A concurrent session's edit.** For a while during the test runs, another session had uncommitted edits to
  `pyproject.toml` and `uv.lock` (a `docs` dependency group); they were reverted before this report. Checked
  afterwards: `git diff HEAD -- pyproject.toml uv.lock` is empty; the `.venv` was last changed at the 0.1.0 re-sync
  above (one package, docling-pdf, nothing else; no docs packages); every pre-commit run used `UV_NO_SYNC=1`, and the
  suite ran `.venv/bin/pytest` directly, so nothing re-synced the environment from the edited files. No run was
  repeated for it.
- Nothing to decide for this step.
