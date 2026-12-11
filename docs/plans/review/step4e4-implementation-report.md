# Step 4e.4 implementation report: `PdfEditor` in Rust, and the final checks of step 4e

Inputs: `LEDGER.md` U1–U9, L40, L42, L54, L60, L62 (3), L63, L70, L99–L105; `review/step4e-scoping.md` §5, §6 row
4e.4, §7 (b) b2, b14; the 4e.1, 4e.2a, 4e.2b, 4e.2c, 4e.3 and 4d.4 reports; `include/docling_pdf.h`,
`include/docling_pdf.hpp` (the C++ `PdfEditor`, whose names Rust mirrors, U1), `tests/cpp/test_sdk_conformance.cpp`
(the runner Rust follows), `docs/api/spec.md`, `rust/`. Base `510e7d2` (branch `main`, tree clean). Route: macOS
arm64, Homebrew rustup with toolchains 1.100.1 and 1.75.0; one short `ubuntu:noble` arm64 container for bindgen only.
No VM, no RHEL replay (b14), no sanitizer run, no load loop, no corpus run (the parity ran once in 4e.3).
**MSVC: not verified. Linux: not verified in 4e.4.**

**Verdict: done.** The Rust crate binds the whole 4e.1–4e.2c editor: `PdfEditor` (`Send + Sync`, not `Clone`),
`PdfEditorPage` (`Clone + Send + Sync`), `EditorOptions`, `AppendOptions`, `OverlayOptions`, and `Source::bytes`.
The bindgen output is regenerated with the pinned generator, with no drift: **177 `dpdf_*` functions**, equal to the
header's 177 `DPDF_API` declarations and to the 177 `dpdf_*` symbols `libdocling_pdf.dylib` exports (name lists
compared, identical). The Rust runner reads `editor.tsv` after `docinfo.tsv`: all **750 rows** pass on both
toolchains, and a seven-row bite fails on exactly those seven rows. The final checks of all of 4e pass (§5.3). No
user decision is open; two host choices are listed in §3 (D1, D2).

## 1. Commits (`510e7d2..`, this report last)

| Commit | Subject |
|---|---|
| `6fbc364` | chore(4e.4): regenerate the Rust bindings for the 4e editor C ABI with the pinned bindgen 0.66.1 |
| `18bfad3` | feat(4e.4): the Rust crate binds `PdfEditor` and `PdfEditorPage`, the option structs, `Source::bytes`; the runner reads `editor.tsv`; the editor threads test |
| `0e92bb6` | docs(4e.4): spec Rust column for §11, `Source::bytes`, §1.10, §10, §12 |
| `ffd7cd1` | chore(4e.4): a SAFETY comment of its own on the two release calls in `editor.rs` that shared one |
| (last) | docs(4e.4): implementation report |

All committed as the configured user with `-s` and the `Co-Authored-By` trailer (`git log --format=%(trailers)`
checked). `18bfad3` was amended once before anything else, to add the new `editor.rs` that the path-limited commit
had left untracked. Checks per commit: `6fbc364`, the old crate over the new bindings, `cargo +1.100.1 test --locked`
20 passed (407 rows); `18bfad3`, 23 passed (750 rows) on 1.100.1 and 1.75.0, `fmt --check` and
`clippy --all-targets` clean; `0e92bb6` is text only (pre-commit on the file); `ffd7cd1` is comments only
(build, fmt, clippy, tests in §5.1).

`git diff --numstat 510e7d2 ffd7cd1`: 9 files, +2,104/−101:

- `rust/docling-pdf-sys/src/bindings.rs` +549 (generated);
- `rust/docling-pdf/src/editor.rs` +849 (new), `lib.rs` +15/−1, `run.rs` +22/−2, `error.rs` +4/−3, `handle.rs` +2;
- `rust/docling-pdf/tests/conformance.rs` +553/−20, `threads.rs` +30/−2;
- `docs/api/spec.md` +80/−73.

Not touched (brief, L60, b14): `include/`, `src/` (C ABI, C++ SDK, engine, parse, edit, `native.cpp`), `app/`, the
Python package, the legacy `PdfEditor`, the compat module, `docling_editor.h`, `tests/conformance/*` (no row, fixture
or generator change), the C, C++ and Python runners, `native_memory.h`, `release_native_memory_every_n_pages`,
`do_thread_safe`, the renderer and the parser/renderer split. Nothing deleted.

## 2. What changed

### 2.1 Bindings (`docling-pdf-sys`)

`bindgen.sh` unchanged, run in one `ubuntu:noble` arm64 container (`docker run --memory 4g --memory-swap 4g`) with
apt `bindgen` 0.66.1, `rustfmt` 1.7.0 and libclang, as 4b.4–4d.4, in a scratch directory under `/Users`. The
container (`docker rm`) and the scratch directory were removed afterwards (`docker ps -a` empty).

**Drift check, both ways:** the header of `654a198` (the last generation, 4d.4) regenerates the committed
`bindings.rs` byte for byte (`cmp`); the current header adds 549 lines and removes none: 69 new `pub fn dpdf_*`
(108 → 177) and the opaque `dpdf_editor_t` and `dpdf_page_view_t` (the error codes 10–12 were already in `654a198`).

**The count, checked three ways:** `grep -c 'pub fn dpdf_'` on `bindings.rs` = 177; the `DPDF_API` declarations of
`include/docling_pdf.h` = 181 occurrences minus the 4 `#define` lines = 177 (L104's host count); `nm -gU` of
`/tmp/step3b1/build-native/libdocling_pdf.dylib` = 177 `_dpdf_*` symbols, and the sorted name lists of the header and
the library are identical.

### 2.2 The safe crate (`docling-pdf`)

New module `editor.rs`, re-exported from the crate root. Names are the C++ SDK's, which are today's Python names
(U1, L99 Q22); 1-based page numbers; every fallible call returns `Result<T, Error>`.

- **`PdfEditor`**: `PdfEditor::open(&Source, EditorOptions)` (load errors as `Parser::load`, with
  `password_supplied`), `PdfEditor::new(EditorOptions)` (the empty document; `strict` or `read_only` is
  `InvalidArgument`, as C++). Reads: `page_count`, `is_modified() -> bool`, `page(page_no, DecodeOptions) -> Page`
  (the request as the option carrier, b4; an eager render is refused by C), `info() -> DocumentInfo`,
  `source() -> Source`, `to_bytes() -> Source` (D1), `get_object(id, depth)`, `trailer(depth)`,
  `root_object(depth) -> String`, `get_fields() -> String`, `has_form`, `has_xfa`, `has_form_on_page(n)`,
  `get_attachment(name) -> Vec<u8>`, `get_page(n) -> PdfEditorPage`, `get_pages_showing_field(name) ->
  Vec<PdfEditorPage>`, `get_page_no(&PdfEditorPage)`. Edits: `set_output_options`, the 4e.2a page edits
  (`remove_page`, `move_page`, `rotate_page`, `set_page_rotation`, `set_page_box`, `scale_page`, `scale_page_to`,
  `transform_page`, `transfer_page_rotation_to_content`, `duplicate_page`, `insert_blank_page`, `insert_page`,
  `add_page`, `draw_text`, `append`, `overlay_page`) and the 4e.2b ones (`add_metadata`, `set_xmp_metadata`,
  `set_page_layout`, `set_page_mode`, `set_open_destination`, `set_page_label`, `add_named_destination`,
  `remove_outline_item`, `move_outline_item`, `clear_outline`, `update_form_field_values`,
  `set_need_appearances_writer`, `flatten_annotations`, `remove_form_field`, `add_link`, `remove_annotations`,
  `add_attachment`, `remove_attachment`, `add_js`, `remove_javascript`). The four that create a page return its
  view. C++'s defaulted parameters are explicit in Rust; `std::optional` is `Option` (an explicit `Some(0)` for an
  optional page number is `InvalidArgument`, as C++); maps are slices of pairs; `box` is `box_name` (a keyword).
- **`PdfEditorPage`**: `page_no`, `mediabox`, `cropbox`, `bleedbox`, `trimbox`, `artbox` (`Rect`), `rotation`,
  `user_unit`, `annotations` (JSON `String`), each a `Result` (`StaleHandle` once the page list changed). Clone =
  retain; the view retains its editor.
- **Options**: `EditorOptions { strict, read_only, preserve_page_labels }` (`Default` false, false, true),
  `AppendOptions { page_nos: Option<Vec<i32>>, before_page_no: Option<i32>, import_outline, outline_item:
  Option<String> }` (`Default` import true), `OverlayOptions { over, fit, ctm: Option<[f64; 6]>, crop, expand }`
  (`Default` over true): the C++ structs.
- **Buffers (L54):** `Source::bytes(&self) -> &[u8]` borrows the source's bytes (a `compile_fail,E0716` doctest:
  `editor.to_bytes()?.bytes()` kept beyond its statement does not compile); `to_bytes()` returns the `Source` that
  holds the written bytes (D1). The JSON texts are copied into a `String` and released (`dpdf_text_release`), the
  attachment bytes into a `Vec<u8>` (`dpdf_bytes_release`), as C++; the views array moves each view's reference
  into the `Vec` and releases only the array (`dpdf_page_views_release(views, 0)`), as C++.
- **Errors**: `ErrorKind::InvalidEdit`, `StaleHandle`, `Write` existed as "reserved (4e)" since 4a.4 and now say
  what produces them; nothing else changed in `error.rs`. `Closed` is still never produced (no `close()`).
- **`unsafe`**: 26 new `unsafe` blocks (24 in `editor.rs`, 2 in `Source::bytes`) and 4 `unsafe impl`s, with 28 `SAFETY` comments; each block has a `// SAFETY:` comment of its own, each
  `Send`/`Sync` pair one comment (the crate's convention). Most fallible calls go through one private macro,
  `c_call!`, whose single block carries the comment for all of them (the handle is retained by its wrapper for the
  call; every pointer argument points into a value the function owns or borrows for the call). `Ref` for the editor
  and the view (`handle.rs`); `PageRequest::to_c` is now `pub(crate)` for the option carrier.

### 2.3 Tests

- **Conformance runner** (`tests/conformance.rs`): reads `editor.tsv` after `docinfo.tsv`; an editor row reads its
  document through a `PdfEditor`, as C++: `open_doc` takes every page by `page(n)` with the row's decode options and
  the `doc` tables from `info()`; the `info` verb reads `info()` after the editor and its source are dropped. The
  editor options (`strict`, `read_only`, `preserve_page_labels`, `edited`, `password`, `do`, `then`) are applied as in
  C++, and `apply_edit` is C++'s token for token. The editor verbs `editor_open` (with `password_supplied`),
  `editor_empty` (also `strict` and `read_only` refused), `editor_page`, `edit` (status, `is_modified`, then
  `unchanged` by byte and page-count comparison with a fresh editor, or the returned number), `read`
  (`get_pages_showing_field` reads the views after the editor is dropped), `view` (the editor dropped before the
  read but for `get_page_no`), `is_modified`, `output` (`source()` shares its bytes: the input's while unmodified,
  `to_bytes`'s after an edit, by pointer), `raw` and `editor_lifetime` (column, text, a render, `info()` and
  `source()` bytes after the editor and its pages are dropped). `stale_handle` joins the status names, as C++. As
  C++, a box kind the typed calls cannot name (`box bogus`) only checks that the row expects `invalid_argument`.
- **`tests/threads.rs`**: the markers check `PdfEditor: Send + Sync` and `PdfEditorPage: Clone + Send + Sync`; a
  `compile_fail,E0599` doctest in `lib.rs` that `PdfEditor` is not `Clone`; new `one_editor_from_several_threads`:
  four scoped threads each rotate a page of one shared `&PdfEditor`, decode it and read its view; the editor then
  moves to a fifth thread and is dropped there, and a view of it reads on a sixth. The race proof for the C calls
  is 4e.1's TSan case; this exercises `Send`, `Sync` and the view's retain in safe Rust.

### 2.4 Spec (`docs/api/spec.md`)

Header (4e.2b–4e.4); §1.10 (handles: `PdfEditorPage` clone, `PdfEditor` not `Clone`; views: `Source::bytes`;
threads: `PdfEditor`, `PdfEditorPage`); §4 (`Source::bytes` Rust cell); §10 (Rust runs `editor.tsv`; the box rule;
the threads test); §11: a **Rust column in all five tables** (60 rows: every C function's Rust signature) and the
intro's Rust paragraph in place of "not yet built"; §12 (Rust removed from the open editor items).

## 3. Choices and deviations

| # | Brief / scoping / C++ | Done | Why |
|---|---|---|---|
| D1 | C++ `to_bytes() -> Column<std::uint8_t>`, Python a `memoryview` | `to_bytes() -> Result<Source>`; `Source::bytes(&self) -> &[u8]` | L54 and U2: the bytes are borrowed from a retained owner, no copy. The C call returns a source; the crate's `Column<T>` is a table view and cannot hold a source; a new byte type would add a type for one call. The `Source` is also what a caller loads into a `Parser` (D-N16). Python's 4e.3 made the same kind of choice (accepted in L105 (2)) |
| D2 | b2 "Rust `Send + Sync`, not `Clone`"; C++ edits are non-`const` | every `PdfEditor` method takes `&self`, edits included | the C editor serialises every call under its own lock from any thread (b3, §1.4, 4e.1's TSan case), so `&self` is sound, and it is what `Sync` is for: threads share one editor by reference or `Arc` and edit it, as in C++ and Python (`std::fs::File`'s `&File` writes are the same idiom). With `&mut self` edits, a shared editor could only be read; nothing returned borrows from the editor, so no Rust borrow needs the exclusivity |
| D3 | C++ default arguments | explicit parameters (`remove_page(n, clean, detach_references)`, `get_object(id, depth)`, `draw_text(…, size, font, color)`); doc comments name Python's defaults | Rust has no default arguments; option structs only where C++ has them (`EditorOptions`, `AppendOptions`, `OverlayOptions`, with `Default`) |
| D4 | C++ `std::map` for `add_metadata`, `update_form_field_values` | slices of pairs, passed in the caller's order | the smallest borrowed form; the C call takes arrays in order |
| D5 | — | `PdfEditor::append` fills `password_supplied` of a `Password` error from its source | the crate's rule (spec §1.10): a `Password` error has it; the runner's status check asserts it |

**Deleted:** nothing.

## 4. Findings (L42)

- **Introduced by 4e.4:** none found. All 343 `editor.tsv` rows passed in Rust on the first full run; the bite
  shows the rows are read.
- **Pre-existing, upstream:** none found while binding 4e.1–4e.2c. No backlog candidate; nothing critical.

## 5. What was run (macOS arm64)

### 5.1 Rust

| Check | Result | Baseline (4d.4) |
|---|---|---|
| `cargo +1.100.1 test --locked` (`DOCLING_PDF_LIB_DIR=/tmp/step3b1/build-native`, `DOCLING_PDF_RESOURCES`) | **23 passed, 0 failed**: conformance "**750 rows, 0 failures**", threads 6, log_callback 1, sys 2, doctests 13 (11 compile_fail, 2 compile) | 20 passed; 407 rows; threads 5; doctests 11 |
| same with 1.75.0 (MSRV) | **23 passed, 0 failed**; 750 rows | 20 passed |
| `cargo fmt --check` (1.100.1) | clean | clean |
| `cargo clippy --locked --all-targets` (1.100.1, after touching the changed files) | clean, 0 warnings | clean |
| **Bite:** seven `editor.tsv` expectations changed in place (`editor_open password=wrong` password → ok; `output edited=1 source` rewritten → file; `raw trailer 2` `/Size` 8 → 9; `do=move_page:1:5 5 word 0` P1 → P2; `edit duplicate_page 1 1` returned 1 → 2; `view then=remove_page… page_no` stale_handle → 3; `get_pages_showing_field name` "1 2" → "1"), restored from a copy | **7 failures**, one per changed row (`editor.tsv:23, 50, 61, 127, 202, 301, 355`), "750 rows, 7 failures"; restored, `git status` clean | — |

### 5.2 Conformance runners (all rows)

| Runner | Result |
|---|---|
| C, `c_consumer` (ctest, `build-native`) | **750 rows, 0 failures**; comma-decimal locale: 750 rows, 0 failures |
| C++, `sdk_conformance` (ctest, `build-native`) | **750 rows + closed, 0 failures** |
| Python, `tests/test_unit_native_conformance.py` (in the whole suite, §5.3) | **750 rows** (`test_conformance_row`, 407 + 343) and the 22 other tests of the file, all passed (the two failures of the suite are elsewhere) |
| Rust, `tests/conformance.rs` | **750 rows, 0 failures** (both toolchains) |

### 5.3 Final checks of all of 4e (once)

| Check | Result | Baseline (4d.4) |
|---|---|---|
| Freshness of the in-tree `_native` (B29) | `docling_pdf/_native…so` 13:18, `libdocling_pdf.dylib` 13:17 (4e.3's `uv sync --reinstall-package`); `find src app include CMakeLists.txt -newer _native…so` finds nothing, and `git diff 9002dd3 HEAD -- src app include CMakeLists.txt docling_pdf` is empty, so no resync | — |
| `cmake --build /tmp/step3b1/build-native`, ctest | build exit 0, **12/12** | 12/12 |
| `cmake --build /tmp/step3b1/build-py`, ctest | build exit 0, **20/20** | 20/20 |
| `uv run --no-sync pytest tests` (whole suite) | **2074 passed, 2 failed, 19 skipped** of 2095 (25 min 6 s, peak RSS 11.7 GB; log `/tmp/step4e4/pytest.log`) | 1719 passed, 2 failed, 18 skipped of 1739 |
| the failures | the same two: `test_unit_performance_report.py::test_incremental_launcher_checks_cache_before_building[compatible-…]`, `[after-sync-…]` (environment-dependent) | the same two |
| `uv run --no-sync pre-commit run --all-files` | **all passed** (ruff format, ruff lint, mypy, uv-lock, locale-safe numbers) | green |

**Test count.** 2095 collected = 1739 (4d) + 356, all in the Python test inputs 4e added (`git diff --stat 8316f10 HEAD --
'tests/*.py' tests/conformance/`; `8316f10` is the 4d.4 report):

- +343 `editor.tsv` rows, which run in Python since 4e.3 (`test_conformance_row`: 407 → 750);
- +12 `tests/test_unit_native_editor.py` (4e.3: the ported F1, F3, F4, raw-object and `is_modified` tests, the
  lifetime test, the copy rules, the racing `close()`);
- +1 `test_editor_page_matches_parser_page_on_the_corpus` (4e.3), opt-in by `DOCLING_PDF_TEST_NATIVE_PARITY=1`, so
  one more skip (not set here; it ran once in 4e.3).

So passed +355 (1719 → 2074) and skipped +1 (18 → 19); the two failures are unchanged. No other difference. 4e.4
added no Python test.

`--no-sync` so `uv run` could not start a rebuild (the scoping's command; the brief's `uv run pytest tests`
without it would only have synced an up-to-date package). Pre-commit ran while the suite ran, both ctests before it,
the cargo checks after it.

## 6. Not verified

- **MSVC / Windows, Linux, CI** (b14, L62 (3)): the Rust changes are platform-independent safe Rust over the
  regenerated bindings; the Ubuntu container ran only bindgen.
- The Rust crate was not run under a sanitizer (scoping §5: Rust reuses the C owner mechanisms); its new `unsafe` is
  C calls on retained handles, the `Send + Sync` of the editor and the view (the editor lock, 4e.1's TSan case), two
  owned-buffer copies and one borrowed slice (`Source::bytes`, the shape of `DocumentInfo::xmp`).
- Edits from several Rust threads at once are exercised by the threads test, not certified beyond 4e.1's TSan case
  (which covers the C editor lock, not this crate).
- No corpus run in Rust (L62 (3); the editor parity ran once through Python in 4e.3).

## 7. Open decisions

None for the user. For the host: D1 (`to_bytes` returns a `Source`, against C++'s byte column) and D2 (edits take
`&self`). Still open from before: as listed in the ledger (Q18, the structure tree).
