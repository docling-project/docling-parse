# Step 4d.4 implementation report: DocumentInfo in Rust, and the final checks of step 4d

Base `52860bc` (branch `main`, tree clean). Inputs: `LEDGER.md` (U1–U9, L40, L42, L60, L62 (3), L63, L70,
L87–L94), `review/step4d-scoping.md` §5, §6 row 4d.4, §7 (b) b13, b16, b17 (amended by L88–L94), the 4d.1, 4d.2,
4d.3, 4b.4 and 4c.4 implementation reports, `docs/api/spec.md`, `include/docling_pdf.h`, `include/docling_pdf.hpp`,
`rust/`. Route: macOS arm64, Homebrew rustup with toolchains 1.100.1 and 1.75.0; one short `ubuntu:noble` arm64
container for bindgen only. No VM, no RHEL replay (b17), no sanitizer run, no load loop, no corpus run (the parity
ran once in 4d.3). **MSVC: not verified. Linux: not verified in 4d.4.**

**Verdict: done.** The Rust crate binds everything 4d.1 and 4d.2 added: `Parser::document_info`, `DocumentInfo` with
its scalar accessors and `page_label(n)`, its six tables (`OutlineTable`, `InfoTable`, `NamedDestinationTable`,
`OpenDestinationTable`, `AttachmentTable`, `ScriptTable`), `Encryption`, the enums `DestinationKind` and
`EncryptionMethod`, and `Column<i64>` for the I64 dtype. `DocumentInfo` and its tables are `Clone + Send + Sync`.
The bindgen output is regenerated with the pinned generator, with no drift. The Rust runner reads `docinfo.tsv` after
`slice.tsv` (L91 D1): all 407 rows pass on both toolchains; a seven-row bite fails on exactly those seven rows. The
final checks of all of 4d pass (§5.3). Nothing outside `rust/` and the spec changed. No user decision is open; the
structure tree (Q18, slice 4d.S) is still open, as before.

## 1. Commits (`52860bc..`, this report last)

| Commit | Subject |
|---|---|
| `654a198` | chore(4d.4): regenerate the Rust bindings for the 4d C ABI with the pinned bindgen 0.66.1 |
| `85ab2b0` | feat(4d.4): the Rust crate binds Parser::document_info, DocumentInfo, its six tables, Encryption, DestinationKind, EncryptionMethod and Column<i64>; the runner reads docinfo.tsv after slice.tsv |
| `5eecd8c` | docs(4d.4): spec Rust column for DocumentInfo, its tables, Encryption and the enums |
| (last) | docs(4d.4): implementation report |

All committed as the configured user with `-s` and the `Co-Authored-By` trailer. Checks per commit: `654a198`, the
old crate over the new bindings, `cargo +1.100.1 test --locked` 18 passed (280 rows); `85ab2b0`, 20 passed, 407 rows,
on 1.100.1 and 1.75.0, `fmt --check` and `clippy --all-targets` clean; `5eecd8c` is text only.

`git diff --numstat 52860bc 5eecd8c`: 9 files, +728/−92:

- `rust/docling-pdf-sys/src/bindings.rs` +119 (generated);
- `rust/docling-pdf/src/info.rs` +306 (new), `lib.rs` +9/−4, `page.rs` +8/−3, `run.rs` +12, `handle.rs` +1;
- `rust/docling-pdf/tests/conformance.rs` +165/−25, `threads.rs` +46/−2;
- `docs/api/spec.md` +62/−58.

Not touched (brief, scoping §4, L60, b14): `include/`, `src/` (C ABI, C++ SDK, engine, parse, edit, `native.cpp`),
`app/`, the Python package, the compat module, `tests/conformance/*` (no row, fixture or generator change), the C,
C++ and Python runners, `native_memory.h`, `release_native_memory_every_n_pages`, `do_thread_safe`, the renderer
and the parser/renderer split. Nothing deleted. The untracked `docs/plans/review/step4d-external-review-prompt.md`
that is in the tree is not this sub-step's and was left alone.

## 2. What changed

### 2.1 Bindings (`docling-pdf-sys`)

`bindgen.sh` unchanged, run in one `ubuntu:noble` arm64 container (`docker run --memory 4g --memory-swap 4g`) with
apt `bindgen` 0.66.1, `rustfmt` 1.7.0 and libclang, as 4b.4 and 4c.4, in a scratch directory under `/Users`. The
container (`docker rm`) and the scratch directory were removed afterwards (`docker ps -a` empty).

**Drift check, both ways:** the header of the commit that last generated the bindings regenerates the committed
`bindings.rs` byte for byte (`cmp`); the current header adds 119 lines and removes none: 108 `pub fn dpdf_*`, equal
to the header's 108 `DPDF_API` functions, plus table kinds 9–14, `DPDF_DTYPE_I64 6`, `DPDF_DESTINATION_*` 0–9,
`DPDF_CRYPT_*` 0–4 and the `dpdf_document_info_t` handle type.

### 2.2 The safe crate (`docling-pdf`)

New module `info.rs`, re-exported from the crate root:

- **`Parser::document_info(&self, DocumentId) -> Result<DocumentInfo>`** (`run.rs`), through the parser's call lock
  as `page_count` (§3 D2).
- **`DocumentInfo`**: a retained handle (clone = retain), `Send + Sync`. `language()`, `page_layout()`,
  `page_mode()`, `viewer_preferences() -> Option<String>`; `pdf_version() -> String`, `extension_level() -> i32`;
  `marked() -> bool`; `encryption() -> Encryption`; `page_label(i32) -> Result<String>`; `xmp() -> Option<&[u8]>`
  (borrowed from the info, with a `compile_fail,E0716` doctest); `outline()`, `info()`, `named_destinations()`,
  `open_destination()`, `attachments()`, `scripts()` returning the table types. The C++ names (U1).
- **Tables**: the six types through the existing `table!` macro (now `pub(crate) use`d from `page.rs`), so they have
  the same generic accessors (`len`, `column::<T>`, `text_column`, `span_column`) and one typed accessor per field,
  named as the field (spec §8.7–§8.12). The destination record is spelled out in the three tables that have it
  (the macro takes fields literally). `Send + Sync`, clone = retain.
- **`Encryption`**: a `Copy` struct with the C++ fields as `pub` fields.
- **Enums**: `DestinationKind { None, Xyz, Fit, FitH, FitV, FitR, FitB, FitBh, FitBv, Unknown }` (`#[repr(i32)]` on
  the C codes; `TryFrom<i32>` with the unknown code as the error, because the `kind` columns hold codes, as in C++);
  `EncryptionMethod { None, Rc4, Aes, Aesv3, Unknown }` (an unknown code panics, as `ImageFormat`, 4c.4 D6).
- **I64**: `impl Element for i64` (`DPDF_DTYPE_I64`), so `Column<i64>`; `AttachmentTable::file_size()`.
- `Ref` for `dpdf_document_info_t` (`handle.rs`); the crate docs' threads and borrows sections name `DocumentInfo`.

### 2.3 Tests

- **Conformance runner** (`tests/conformance.rs`): reads `slice.tsv`, then `docinfo.tsv` (L91 D1); a row's location
  is now `file:line`. New: the `info` verb (its own parser, the row's password for `encryption <password>`; the info
  is read after its parser and source are dropped), `info_after_unload` (a contract verb: `document_info` during a
  run, its title and page columns read after the info, table, run, unload, parser and source are gone, and
  `document_info` of the unloaded document is `invalid_argument`), `i64`, the six DocumentInfo tables with `doc` in
  the page column for `rows`, `text`, `f64`, `i32`, `u8`, `i64`, `points`, `bad_field`. A table kind of the other
  owner (`1 outline`, `doc char`) is not expressible through the typed calls, so, as C++ and Python, the runner
  checks only that such a row expects `invalid_argument`. `near` now matches an expected `nan` to NaN, the C++ rule.
- **`tests/threads.rs`**: the markers check the seven new types and `Column<i64>` as `Clone + Send + Sync`; new
  `one_document_info_from_several_threads` reads one info (its parser dropped) from four scoped threads and a clone
  from a fifth: outline titles, destination names, a page label and the XMP bytes equal the serial reads. The race
  proof for the C calls is 4d.2's TSan case; this test exercises `Sync` and `Clone` in safe Rust.

### 2.4 Spec (`docs/api/spec.md`)

Header (4d.4 in Rust); §1.10 (handles, views incl. `i64` and the XMP bytes, threads); the Rust cells of §5
(`document_info`), §5.1 (every scalar, the tables, retain/release; the encryption-method and destination-kind enum
tables), §8 (the table list, `i64`), §8.7–§8.12 (every field); §10 (Rust runs `docinfo.tsv`; the other-owner rule;
the threads test); §11 (Rust removed from the open `DocumentInfo` items).

## 3. Choices and deviations

| # | Brief / scoping / spec | Done | Why |
|---|---|---|---|
| D1 | brief: "its six tables and row views" | tables with typed column accessors; **no row views** | Rust mirrors C++ (U1), which has none, and the Rust page tables have none since 4b.4 (spec §8 Rust column); row views are Python's (spec §1.9). Adding them for DocumentInfo only would be a new surface in one language. The Python row-view names were not needed, since no Rust type takes them |
| D2 | b2: "from any thread" | `document_info` takes the parser's call lock, as `page_count` | the same choice as Python's accepted L94 D1, for one rule across the parser calls. In Rust, `Parser` is `Send` only, so the only concurrent caller is a `Run` consumed on another thread: `document_info` then waits while that thread is blocked in `next` (spec §5 Rust cell, crate doc). Without the lock it would also be sound per the C contract while `next` runs, but run release from the other thread concurrent with `document_info` is not what 4d.2's TSan case certifies; nothing measured asks for it (L70) |
| D3 | U1 names | `DestinationKind::FitBh`, `FitBv`, `EncryptionMethod::Aesv3` | the C++ names `fit_bh`, `fit_bv`, `aesv3` in Rust's camel case, as 4c.4 did (`Jbig2`) |
| D4 | — | text scalars are copies (`String`), the XMP packet a borrowed `&[u8]` | as C++ (copies) for text; the byte view borrows as `Image::pixels` and `EncodedImage::bytes` (U2: no copy). Text is decoded with `from_utf8_lossy`, identical on the valid UTF-8 the library guarantees (spec §5.1), so the getters stay infallible as in C++ |
| D5 | — | `DestinationKind: TryFrom<i32>`, no `kind_enum()` column accessor | the column holds codes as in C++ (`DestinationKind(o.kind()[0])` there); one std conversion is the smallest way to name them |
| D6 | brief: "`Clone + Send + Sync`" | `DocumentInfo`, the six tables, `Encryption` (`Copy`), `Column<i64>` | immutable once built (spec §1.4, 4d.2's TSan case); checked by the markers and the new threads test |

**Deleted:** nothing.

## 4. Findings (L42)

No bug was found in 4d.1–4d.3 code while binding it: all 126 `docinfo.tsv` rows passed in Rust on the first full
run, and the bite shows the rows are read. No backlog candidate. Nothing critical.

## 5. What was run (macOS arm64)

### 5.1 Rust

| Check | Result | Baseline (4c.4 / 4d.2) |
|---|---|---|
| `cargo +1.100.1 test --locked` (`DOCLING_PDF_LIB_DIR=/tmp/step3b1/build-native`, `DOCLING_PDF_RESOURCES=docling_pdf/pdf_resources`) | **20 passed, 0 failed**: conformance "**407 rows, 0 failures**", threads 5, log_callback 1, sys 2, doctests 11 (9 compile_fail, 2 compile) | 18 passed; 280 rows; threads 4; doctests 10 |
| same with `cargo +1.75.0` (MSRV) | **20 passed, 0 failed**; 407 rows | 18 passed |
| `cargo fmt --check` (1.100.1) | clean | clean |
| `cargo clippy --locked --all-targets` (1.100.1, after touching the changed files) | clean, 0 warnings | clean |
| **Bite:** seven `docinfo.tsv` expectations changed in place (XMP size 342 → 343, outline 0 page 2 → 3, `info_after_unload`'s page 2 → 1, the encrypted `/P` −4 → −5, `page_label 2` `p-1` → `p-2`, the open destination's NaN argument → 1, `file_size` 11 → 12), restored from a copy | **7 failures**, one per changed row (`docinfo.tsv:21, 36, 81, 86, 88, 139, 149`); restored, `git status` clean | — |
| `compile_fail,E0716` of `DocumentInfo::xmp` in a scratch crate (removed after) | exactly one error, E0716; the keep-the-info twin compiles | — |

### 5.2 Conformance runners (all rows)

| Runner | Result |
|---|---|
| C, `c_consumer` (ctest, `build-native`) | **407 rows, 0 failures**; comma-decimal locale: 407 rows, 0 failures |
| C++, `sdk_conformance` (ctest, `build-native`) | **407 rows + closed, 0 failures** |
| Python, `tests/test_unit_native_conformance.py` (in the whole suite, §5.3) | **407 rows** (281 + 126) and the 22 other tests of the file, all passed (no failure in the file) |
| Rust, `tests/conformance.rs` | **407 rows, 0 failures** (both toolchains) |

### 5.3 Final checks of all of 4d (once)

| Check | Result | Baseline |
|---|---|---|
| Freshness of the installed `_native` (B29) | `_native` 18:00:02 and `libdocling_pdf.dylib` 17:59:45 (4d.3's `uv sync --reinstall-package`); `find src app include CMakeLists.txt -newer _native…so` finds nothing; 4d.4 changed no native source, so no resync | — |
| `cmake --build /tmp/step3b1/build-native`, ctest | **12/12** | 12/12 |
| `cmake --build /tmp/step3b1/build-py`, ctest | **20/20** | 20/20 |
| `uv run --no-sync pytest tests` (whole suite) | **1719 passed, 2 failed, 18 skipped** of 1739 (24 min 23 s, peak RSS 12.8 GB; log `/tmp/step4d4/pytest.log`) | 4c: 1591 passed, 2 failed, 17 skipped of 1610 |
| the failures | the same two: `test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building[compatible-…]`, `[after-sync-…]` (environment-dependent) | the same two |
| `uv run --no-sync pre-commit run --all-files` | **all passed** (ruff format, ruff lint, mypy, uv-lock, locale-safe numbers) | green |

**Test count.** 1739 collected = 1610 (4c) + 129, all in the test inputs changed since 4c.4 (`git diff --stat bb85fb1 HEAD --
'tests/*.py' tests/conformance/slice.tsv tests/conformance/docinfo.tsv`):

- +1 the 4c fix-up's row in `slice.tsv` (280 → 281 rows, a `test_conformance_row` case);
- +126 `docinfo.tsv` rows, which run in Python since 4d.3 (L91 D1);
- +1 `test_info_views_keep_their_owner_alive` (4d.3);
- +1 `test_native_document_info_matches_legacy_on_the_corpus` (4d.3), opt-in by `DOCLING_PDF_TEST_NATIVE_PARITY=1`, so
  one more skip (not set here; L62 (3): the parity ran once in 4d.3).

So passed +128 (1591 → 1719) and skipped +1 (17 → 18); the two failures are unchanged. No other difference. `--no-sync`
so `uv run` could not start a rebuild; pre-commit ran while the suite ran, ctest before it.

## 6. Not verified

- **MSVC / Windows, Linux, CI** (b17, L62 (3)): the Rust changes are platform-independent safe Rust over the
  regenerated bindings; the Ubuntu container ran only bindgen.
- The Rust crate was not run under a sanitizer; its new `unsafe` is the `Send + Sync` of `DocumentInfo` and the six
  tables (immutable once built, 4d.2's TSan case) and one raw-slice borrow (`xmp`) of the shape of `Image::pixels`.
- `document_info` concurrent with a `Run` dropped on another thread (D2 avoids it by the lock).
- No corpus run in Rust (L62 (3); the corpus ran once through Python in 4d.3).

## 7. Open decisions

None for the user from 4d.4. For the host: D1 (no row views in Rust, against the brief's wording), D2 (the call lock,
as Python's L94 D1). Still open from before: **Q18** (the structure tree, slice 4d.S): per L90 (2), the host asks the
user whether to review 4d without it.
